#define _POSIX_C_SOURCE 200809L
#include "../src/config.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    Config cfg;
    unsigned char stage[10001];
    int fifo[64], head, count, busy[8];
    bool stop_seen[9], stopped[8];
    int enqueues, dequeues, completions;
    long long sum;
} Replay;

static bool id_number(const char *s, int low, int high, int *n)
{
    if (*s < '0' || *s > '9' || (*s == '0' && s[1])) return false;
    return parse_int(s,n) && *n >= low && *n <= high;
}

static const char *apply(Replay *r, char *row, int seq)
{
    char *f[6] = {row};
    for (int i=1; i<6; i++) {
        char *split = strchr(f[i-1], ',');
        if (!split) return "too few columns";
        *split = 0;
        f[i] = split+1;
    }
    int n, occupancy;
    if (strchr(f[5], ',')) return "too many columns";
    if (!id_number(f[0],seq,seq,&n)) return "incorrect sequence";
    if (!id_number(f[4],0,r->cfg.capacity,&occupancy)) return "invalid occupancy";
    bool enq = !strcmp(f[2],"ENQ"), deq = !strcmp(f[2],"DEQ");
    bool done = !strcmp(f[2],"DONE"), put_stop = !strcmp(f[2],"STOP_ENQ");
    bool get_stop = !strcmp(f[2],"STOP_GET");
    if (!(enq || deq || done || put_stop || get_stop)) return "unknown event";
    int actor = 0, job;
    if (put_stop) {
        if (strcmp(f[1],"MAIN")) return "MAIN must enqueue STOP";
    } else {
        char prefix = enq ? 'P' : 'C';
        int limit = enq ? r->cfg.producers : r->cfg.consumers;
        if (f[1][0] != prefix || !id_number(f[1]+1,0,limit-1,&actor)) return "invalid actor";
        if (!enq && r->stopped[actor]) return "consumer already stopped";
    }
    if (put_stop || get_stop) {
        if (strncmp(f[3],"STOP",4) || !id_number(f[3]+4,1,r->cfg.consumers,&n))
            return "invalid STOP ID";
        job = -n;
    } else if (!id_number(f[3],1,r->cfg.jobs,&job)) return "invalid job ID";
    if (!done && strcmp(f[5],"-")) return "unexpected result";
    if (enq || put_stop) {
        if (enq) {
            if ((job-1)%r->cfg.producers != actor) return "wrong producer";
            if (r->stage[job]) return "duplicate ENQ";
            r->stage[job] = 1;
            r->enqueues++;
        } else {
            if (r->enqueues != r->cfg.jobs) return "early STOP";
            if (r->stop_seen[-job]) return "duplicate STOP";
            r->stop_seen[-job] = true;
        }
        if (r->count == r->cfg.capacity) return "FIFO overflow";
        r->fifo[(r->head+r->count)%r->cfg.capacity] = job;
        r->count++;
    } else if (deq || get_stop) {
        if (r->busy[actor]) return "consumer still has a job";
        if (!r->count || r->fifo[r->head] != job) return "record is not FIFO head";
        r->head = (r->head+1)%r->cfg.capacity;
        r->count--;
        if (get_stop) r->stopped[actor] = true;
        else {
            r->busy[actor] = job;
            r->stage[job] = 2;
            r->dequeues++;
        }
    } else {
        if (r->busy[actor] != job || r->stage[job] != 2) return "DONE without matching DEQ";
        int payload = (37*job+11*r->cfg.seed)%1000;
        int expected = job + payload*(1+(job+r->cfg.seed)%5);
        if (!parse_int(f[5],&n) || n != expected) return "incorrect DONE result";
        r->busy[actor] = 0;
        r->stage[job] = 3;
        r->completions++;
        r->sum += n;
    }
    return r->count == occupancy ? NULL : "occupancy differs from replay";
}

static const char *finish(const Replay *r)
{
    if (r->count) return "FIFO still contains records";
    for (int i=0; i<r->cfg.consumers; i++) {
        if (r->busy[i]) return "unfinished consumer job";
        if (!r->stopped[i] || !r->stop_seen[i+1]) return "missing STOP";
    }
    for (int j=1; j<=r->cfg.jobs; j++) if (r->stage[j] != 3) return "missing job";
    return NULL;
}

int main(int argc, char **argv)
{
    Replay r = {0};
    if (argc != 3) { fprintf(stderr,"Usage: %s CONFIG EVENTS\n",argv[0]); return 1; }
    if (!read_config(argv[1],&r.cfg)) { puts("FAIL event 0: invalid configuration"); return 1; }
    FILE *file = fopen(argv[2],"r");
    if (!file) { perror(argv[2]); puts("FAIL event 0: cannot open trace"); return 1; }
    char *line = NULL;
    size_t size = 0;
    ssize_t len;
    int seq = 0;
    const char *why = NULL;
    while ((len=getline(&line,&size,file)) >= 0) {
        if (memchr(line,0,(size_t)len)) why = "embedded NUL";
        if (len && line[len-1]=='\n') line[--len]=0;
        if (len && line[len-1]=='\r') line[--len]=0;
        if (!why && seq==0 && strcmp(line,"seq,actor,event,job_id,occupancy,result"))
            why = "incorrect CSV header";
        if (!why && seq) why = apply(&r,line,seq);
        if (why) break;
        seq++;
    }
    bool at_eof = why == NULL;
    if (!why && ferror(file)) why = "trace read error";
    if (!why && !seq) why = "missing header";
    if (!why) why = finish(&r);
    free(line);
    if (fclose(file) && !why) why = "trace close error";
    if (why) {
        if (at_eof) printf("FAIL EOF: %s\n",why);
        else printf("FAIL event %d: %s\n",seq,why);
        return 1;
    }
    printf("PASS produced=%d dequeued=%d completed=%d result_sum=%lld events=%d\n",
           r.enqueues,r.dequeues,r.completions,r.sum,seq-1);
    return 0;
}
