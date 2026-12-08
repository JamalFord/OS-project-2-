#include <pthread.h>
#include <stdio.h>
#include "thread_check.h"

static void *worker(void *argument)
{
    const int id = *(const int *)argument;
    printf("Worker %d finished\n", id);
    return NULL;
}

int main(void)
{
    pthread_t workers[2];
    int ids[] = {0, 1};
    for (int i = 0; i < 2; i++)
        check_thread(pthread_create(&workers[i], NULL, worker, &ids[i]), "create worker");
    for (int i = 0; i < 2; i++)
        check_thread(pthread_join(workers[i], NULL), "join worker");

    puts("Main joined both workers");
    return 0;
}
