/* Host-only shape of the KOS API used by mp_data_kos.c. The test implements
 * it with actual Windows threads. This is not KOS ABI or SH-4 build evidence. */
#ifndef TEST_MP_DATA_KOS_THREAD_H
#define TEST_MP_DATA_KOS_THREAD_H
#include <stdbool.h>
#include <stddef.h>
#define PRIO_DEFAULT 10
typedef struct test_thread kthread_t;
typedef struct { bool create_detached; size_t stack_size; int prio; const char *label; } kthread_attr_t;
kthread_t *thd_create_ex(const kthread_attr_t *attr, void *(*fn)(void *), void *arg);
int thd_join(kthread_t *thread, void **value);
void thd_sleep(unsigned ms);
void thd_pass(void);
const char *mp_data_test_root(void);
#endif
