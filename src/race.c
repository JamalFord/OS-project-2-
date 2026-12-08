#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include "thread_check.h"

static atomic_int counter = 0;
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t both_read = PTHREAD_COND_INITIALIZER;
static int readers;
static int sequence;
static bool forced;

static void *increment(void *argument)
{
    const int worker = *(const int *)argument;
    check_thread(pthread_mutex_lock(&mutex), "lock increment");
    int value = atomic_load_explicit(&counter, memory_order_relaxed);
    printf("%d worker=%d READ private=%d\n", ++sequence, worker, value);
    value++;

    if (forced) {
        readers++;
        if (readers == 2)
            check_thread(pthread_cond_broadcast(&both_read), "open read gate");
        while (readers < 2)
            check_thread(pthread_cond_wait(&both_read, &mutex), "wait for both reads");
    }

    atomic_store_explicit(&counter, value, memory_order_relaxed);
    printf("%d worker=%d WRITE private=%d\n", ++sequence, worker, value);
    check_thread(pthread_mutex_unlock(&mutex), "unlock increment");
    return NULL;
}

int main(int argc, char **argv)
{
    if (argc != 2 || (strcmp(argv[1], "forced") && strcmp(argv[1], "repaired"))) {
        fprintf(stderr, "Usage: %s forced|repaired\n", argv[0]);
        return EXIT_FAILURE;
    }
    forced = strcmp(argv[1], "forced") == 0;
    pthread_t workers[2];
    int ids[] = {0, 1};
    for (int i = 0; i < 2; i++)
        check_thread(pthread_create(&workers[i], NULL, increment, &ids[i]), "create worker");
    for (int i = 0; i < 2; i++)
        check_thread(pthread_join(workers[i], NULL), "join worker");
    int final = atomic_load_explicit(&counter, memory_order_relaxed);
    printf("%d MAIN final=%d\n", ++sequence, final);
    check_thread(pthread_cond_destroy(&both_read), "destroy read gate");
    check_thread(pthread_mutex_destroy(&mutex), "destroy mutex");
    return final == (forced ? 1 : 2) ? EXIT_SUCCESS : EXIT_FAILURE;
}
