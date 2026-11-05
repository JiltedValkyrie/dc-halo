#ifndef TEST_DIRECTORY_KOS_H
#define TEST_DIRECTORY_KOS_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
typedef struct {void *(*run)(void *);void *argument;int done;} kthread_t;
typedef struct {bool create_detached;size_t stack_size;int prio;const char *label;} kthread_attr_t;
typedef struct {unsigned port,unit;} maple_device_t;
typedef int mutex_t;
#define MUTEX_INITIALIZER 0
#define PRIO_DEFAULT 10
#define MAPLE_FUNC_MEMCARD 1
kthread_t *thd_create_ex(const kthread_attr_t *,void *(*)(void *),void *);
int thd_join(kthread_t *,void **);
int thd_set_prio(kthread_t *,int);
kthread_t *thd_get_current(void);
void thd_pass(void);
void thd_sleep(unsigned);
uint64_t timer_ms_gettime64(void);
maple_device_t *maple_enum_type(int,int);
int mutex_lock_timed(mutex_t *,unsigned);
int mutex_unlock(mutex_t *);
#endif
