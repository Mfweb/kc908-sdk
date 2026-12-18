/*
 * Copyright (c) 2026 Mfweb <h@i2s.io>
 * SPDX-License-Identifier: MIT
 *
 * @file test_sdk_race.c
 * @module host/sdk/tests
 * @brief Multithreaded concurrency & TSan regression test for HOST-03 and HOST-11
 * @author Mfweb <h@i2s.io>
 * @date 2026-12-17
 */

#include "ktos_sdk.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

typedef HANDLE test_thread_t;
typedef volatile LONG test_atomic_t;

static void set_test_env(const char *name, const char *value) {
    SetEnvironmentVariableA(name, value);
}

static void sleep_ms(unsigned ms) {
    Sleep(ms);
}

static int atomic_load_i(const test_atomic_t *v) {
    return (int)InterlockedCompareExchange((volatile LONG *)v, 0, 0);
}

static void atomic_store_i(test_atomic_t *v, int value) {
    InterlockedExchange(v, (LONG)value);
}

static int start_thread(test_thread_t *t, DWORD(WINAPI *fn)(void *), void *arg) {
    *t = CreateThread(NULL, 0, fn, arg, 0, NULL);
    return *t != NULL ? 0 : -1;
}

static void join_thread(test_thread_t t) {
    WaitForSingleObject(t, INFINITE);
    CloseHandle(t);
}

#define THREAD_RET DWORD WINAPI
#define THREAD_END return 0
#else
#include <errno.h>
#include <pthread.h>
#include <stdatomic.h>
#include <time.h>

typedef pthread_t test_thread_t;
typedef atomic_int test_atomic_t;

static void set_test_env(const char *name, const char *value) {
    if (value) {
        setenv(name, value, 1);
    } else {
        unsetenv(name);
    }
}

static void sleep_ms(unsigned ms) {
    struct timespec req = {
        .tv_sec = (time_t)(ms / 1000u),
        .tv_nsec = (long)(ms % 1000u) * 1000000L,
    };
    while (nanosleep(&req, &req) != 0 && errno == EINTR) {
    }
}

static int atomic_load_i(const test_atomic_t *v) {
    return atomic_load(v);
}

static void atomic_store_i(test_atomic_t *v, int value) {
    atomic_store(v, value);
}

static int start_thread(test_thread_t *t, void *(*fn)(void *), void *arg) {
    return pthread_create(t, NULL, fn, arg);
}

static void join_thread(test_thread_t t) {
    pthread_join(t, NULL);
}

#define THREAD_RET void *
#define THREAD_END return NULL
#endif

typedef int (*legacy_status_fn)(ktos_device *);

typedef struct {
    ktos_device *device;
    legacy_status_fn status_fn;
    test_atomic_t done;
} race_ctx;

static THREAD_RET iq_reader_worker(void *arg) {
    race_ctx *ctx = (race_ctx *)arg;
    uint32_t *buf = malloc(65536u);
    assert(buf != NULL);

    while (!atomic_load_i(&ctx->done)) {
        uint32_t actual = 0;
        (void)ktos_iq_read(ctx->device, buf, 65536u, &actual);
        int st = ctx->status_fn(ctx->device);
        assert(st == 0 || st == 2);
    }

    free(buf);
    THREAD_END;
}

static THREAD_RET status_poller_worker(void *arg) {
    race_ctx *ctx = (race_ctx *)arg;
    char msg[256];

    while (!atomic_load_i(&ctx->done)) {
        int st = ctx->status_fn(ctx->device);
        assert(st == 0 || st == 2);
        (void)ktos_error(ctx->device, msg, sizeof(msg));
    }
    THREAD_END;
}

static THREAD_RET mcp_rpc_worker(void *arg) {
    race_ctx *ctx = (race_ctx *)arg;
    char json[1024];

    for (unsigned i = 0; i < 40u; i++) {
        uint32_t needed = 0;
        const char *cmd = (i & 1u) ? "action ptt 0" : "capabilities";
        int rc = ktos_rpc(ctx->device, cmd, json, sizeof(json), &needed);
        assert(rc == 0);
        int st = ctx->status_fn(ctx->device);
        assert(st == 0 || st == 2);
    }
    THREAD_END;
}

static void test_iq_read_stop_concurrency(legacy_status_fn status_fn) {
    set_test_env("KTOS_TEST_FAILURE", NULL);
    set_test_env("KTOS_TEST_MODE", "1");

    ktos_device *device = NULL;
    assert(ktos_open(0, &device) == 0 && device != NULL);
    assert(ktos_iq_command(device, 6u, NULL, 0u) == 0);

    race_ctx ctx = {.device = device, .status_fn = status_fn};
    atomic_store_i(&ctx.done, 0);

    test_thread_t reader;
    test_thread_t poller;
    assert(start_thread(&reader, iq_reader_worker, &ctx) == 0);
    assert(start_thread(&poller, status_poller_worker, &ctx) == 0);

    for (unsigned i = 0; i < 40u; i++) {
        sleep_ms(2u);
        assert(ktos_iq_stop(device) == 0);
        assert(ktos_iq_command(device, 6u, NULL, 0u) == 0);
        /* Trigger sdk_failure() writes concurrently with legacy_status() reads. */
        char     reply[64];
        uint32_t needed = 0;
        (void)ktos_rpc(device, "capabilities", reply, sizeof(reply), &needed);
    }

    atomic_store_i(&ctx.done, 1);
    assert(ktos_iq_stop(device) == 0);
    join_thread(reader);
    join_thread(poller);

    ktos_close(device);
}

static void test_mcp_rpc_concurrency(legacy_status_fn status_fn) {
    set_test_env("KTOS_TEST_FAILURE", NULL);
    set_test_env("KTOS_TEST_FORBID_STOP", NULL);
    set_test_env("KTOS_TEST_MODE", "2");

    ktos_device *device = NULL;
    assert(ktos_open(0, &device) == 0 && device != NULL);

    race_ctx ctx = {.device = device, .status_fn = status_fn};
    atomic_store_i(&ctx.done, 0);

    test_thread_t t1;
    test_thread_t t2;
    assert(start_thread(&t1, mcp_rpc_worker, &ctx) == 0);
    assert(start_thread(&t2, mcp_rpc_worker, &ctx) == 0);

    join_thread(t1);
    join_thread(t2);

    ktos_close(device);
}

int main(void) {
    void **api = (void **)kcsdr_init();
    legacy_status_fn status_fn = (legacy_status_fn)api[22];
    assert(status_fn != NULL);

    test_iq_read_stop_concurrency(status_fn);
    test_mcp_rpc_concurrency(status_fn);

    puts("SDK concurrency / race regression PASS");
    return 0;
}
