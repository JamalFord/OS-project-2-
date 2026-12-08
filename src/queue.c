#define _POSIX_C_SOURCE 200809L
#include "config.h"
#include "thread_check.h"
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <semaphore.h>
#include <time.h>
#include <unistd.h>

typedef enum { ENQ, DEQ, DONE, STOP_ENQ, STOP_GET } Kind;
typedef struct { Kind kind; int actor, job, count, result; } Event;
typedef struct {
    Config cfg;
    int slots[64], head, tail, count, peak;
    int produced, dequeued, completed, used;
    long long sum;
    Event *log;
    bool sem_mode;
    pthread_mutex_t lock;
    pthread_cond_t not_empty, not_full;
    sem_t *empty, *full;
} Queue;
typedef struct { Queue *q; int id; } Worker;

static void fail(const char *what) { perror(what); exit(EXIT_FAILURE); }

static sem_t *make_permit(char tag, unsigned initial)
{
    char name[32];
    snprintf(name, sizeof name, "/os2_%ld_%c", (long)getpid(), tag);
    sem_t *s = sem_open(name, O_CREAT | O_EXCL, 0600, initial);
    if (s == SEM_FAILED) fail("sem_open");
    if (sem_unlink(name)) fail("sem_unlink");
    return s;
}

static void reserve(sem_t *permit)
{
    while (sem_wait(permit)) if (errno != EINTR) fail("sem_wait");
}

static void record(Queue *q, Kind kind, int actor, int job, int result)
{
    q->log[q->used++] = (Event){kind, actor, job, q->count, result};
}

static void put(Queue *q, int job, int actor)
{
    if (q->sem_mode) reserve(q->empty);
    check_thread(pthread_mutex_lock(&q->lock), "lock put");
    while (!q->sem_mode && q->count == q->cfg.capacity)
        check_thread(pthread_cond_wait(&q->not_full, &q->lock), "wait for space");
    q->slots[q->tail] = job;
    q->tail = (q->tail + 1) % q->cfg.capacity;
    q->count++;
    if (q->peak < q->count) q->peak = q->count;
    if (job > 0) q->produced++;
    record(q, job > 0 ? ENQ : STOP_ENQ, actor, job, 0);
    if (!q->sem_mode) check_thread(pthread_cond_signal(&q->not_empty), "signal item");
    check_thread(pthread_mutex_unlock(&q->lock), "unlock put");
    if (q->sem_mode && sem_post(q->full)) fail("post full");
}

static int get(Queue *q, int actor)
{
    if (q->sem_mode) reserve(q->full);
    check_thread(pthread_mutex_lock(&q->lock), "lock get");
    while (!q->sem_mode && !q->count)
        check_thread(pthread_cond_wait(&q->not_empty, &q->lock), "wait for item");
    int job = q->slots[q->head];
    q->head = (q->head + 1) % q->cfg.capacity;
    q->count--;
    if (job > 0) q->dequeued++;
    record(q, job > 0 ? DEQ : STOP_GET, actor, job, 0);
    if (!q->sem_mode) check_thread(pthread_cond_signal(&q->not_full), "signal space");
    check_thread(pthread_mutex_unlock(&q->lock), "unlock get");
    if (q->sem_mode && sem_post(q->empty)) fail("post empty");
    return job;
}

static void *produce(void *arg)
{
    Worker *w = arg;
    for (int j = w->id + 1; j <= w->q->cfg.jobs; j += w->q->cfg.producers)
        put(w->q, j, w->id);
    return NULL;
}

static void *consume(void *arg)
{
    Worker *w = arg;
    Queue *q = w->q;
    int j;
    while ((j = get(q, w->id)) > 0) {
        int units = 1 + (j + q->cfg.seed) % 5;
        if (q->cfg.delay_ms) {
            struct timespec delay = {0, units * q->cfg.delay_ms * 1000000L};
            while (nanosleep(&delay, &delay)) if (errno != EINTR) fail("nanosleep");
        }
        int result = ((37*j + 11*q->cfg.seed) % 1000) * units + j;
        check_thread(pthread_mutex_lock(&q->lock), "lock completion");
        q->completed++;
        q->sum += result;
        record(q, DONE, w->id, j, result);
        check_thread(pthread_mutex_unlock(&q->lock), "unlock completion");
    }
    return NULL;
}

static void write_events(const Queue *q, const char *path)
{
    const char *names[] = {"ENQ","DEQ","DONE","STOP_ENQ","STOP_GET"};
    FILE *f = fopen(path, "wx");
    if (!f) fail(path);
    fputs("seq,actor,event,job_id,occupancy,result\n", f);
    for (int i = 0; i < q->used; i++) {
        Event e = q->log[i];
        fprintf(f, "%d,", i+1);
        if (e.kind == STOP_ENQ) fputs("MAIN", f);
        else fprintf(f, "%c%d", e.kind == ENQ ? 'P' : 'C', e.actor);
        fprintf(f, ",%s,", names[e.kind]);
        if (e.job < 0) fprintf(f, "STOP%d", -e.job);
        else fprintf(f, "%d", e.job);
        fprintf(f, ",%d,", e.count);
        if (e.kind == DONE) fprintf(f, "%d\n", e.result);
        else fputs("-\n", f);
    }
    if (ferror(f) || fclose(f)) fail(path);
}

int main(int argc, char **argv)
{
    if (argc != 4 || (strcmp(argv[1],"cv") && strcmp(argv[1],"sem"))) {
        fprintf(stderr, "Usage: %s cv|sem CONFIG PATH/events.csv\n", argv[0]); return 1;
    }
    Queue q = {0};
    if (!read_config(argv[2], &q.cfg)) return 1;
    q.sem_mode = !strcmp(argv[1],"sem");
    q.log = calloc((size_t)(3*q.cfg.jobs + 2*q.cfg.consumers), sizeof *q.log);
    if (!q.log) fail("calloc");
    check_thread(pthread_mutex_init(&q.lock, NULL), "init mutex");
    if (q.sem_mode) {
        q.empty = make_permit('e', (unsigned)q.cfg.capacity);
        q.full = make_permit('f', 0);
    } else {
        check_thread(pthread_cond_init(&q.not_empty,NULL), "init not_empty");
        check_thread(pthread_cond_init(&q.not_full,NULL), "init not_full");
    }
    pthread_t producers[8], consumers[8];
    Worker p[8], c[8];
    struct timespec start, end;
    if (clock_gettime(CLOCK_MONOTONIC, &start)) fail("clock");
    for (int i = 0; i < q.cfg.consumers; i++) {
        c[i] = (Worker){&q,i};
        check_thread(pthread_create(&consumers[i],NULL,consume,&c[i]), "create consumer");
    }
    for (int i = 0; i < q.cfg.producers; i++) {
        p[i] = (Worker){&q,i};
        check_thread(pthread_create(&producers[i],NULL,produce,&p[i]), "create producer");
    }
    for (int i = 0; i < q.cfg.producers; i++)
        check_thread(pthread_join(producers[i],NULL), "join producer");
    for (int i = 1; i <= q.cfg.consumers; i++) put(&q,-i,-1);
    for (int i = 0; i < q.cfg.consumers; i++)
        check_thread(pthread_join(consumers[i],NULL), "join consumer");
    if (clock_gettime(CLOCK_MONOTONIC, &end)) fail("clock");
    write_events(&q, argv[3]);
    double ms = 1000.0*(end.tv_sec-start.tv_sec) + (end.tv_nsec-start.tv_nsec)/1e6;
    printf("jobs=%d\nproduced=%d\ndequeued=%d\ncompleted=%d\nresult_sum=%lld\n"
           "max_occupancy=%d\nelapsed_ms=%.3f\n", q.cfg.jobs, q.produced, q.dequeued,
           q.completed,q.sum,q.peak,ms);
    if (q.sem_mode) {
        if (sem_close(q.empty) || sem_close(q.full)) fail("sem_close");
    } else {
        check_thread(pthread_cond_destroy(&q.not_empty), "destroy not_empty");
        check_thread(pthread_cond_destroy(&q.not_full), "destroy not_full");
    }
    check_thread(pthread_mutex_destroy(&q.lock), "destroy mutex");
    free(q.log);
    return 0;
}
