# Concurrent job processor design

Target C11 on Linux with POSIX threads. Use seed 7 for both the public and personal tests.
Each producer p inserts job IDs starting at p + 1 and stepping by the number of producers.
Each consumer removes one record at a time. For a real job it releases the queue mutex,
processes the job, then locks briefly to record DONE before taking another record.

Use a circular array with a head index, a tail index and a count. Put writes at the tail.
Get removes from the head. Both advance their index modulo capacity. One mutex protects
the array, indices, count, event sequence and shared statistics. Count includes STOP records
and equals the number of queued records. It stays between zero and capacity. Exclusive
access preserves FIFO removal. Disjoint producer IDs and one removal per record give each
real job exactly one consumer.

In CV mode, put waits while count equals capacity and get waits while count equals zero.
After a change, signal the opposite condition under the mutex. In semaphore mode, put
reserves an empty slot and get reserves a full slot before locking. Update the queue and
log under the mutex, unlock, then post the opposite permit.

Start all workers before joining any. After joining every producer, main inserts one
distinct STOP per consumer using ordinary put. Each consumer exits upon removing a STOP.
With continued scheduling and finite processing, consumers free space for each remaining
put. FIFO places every real job ahead of the STOP records. Main joins all consumers.

## Six-event hand trace (illustrative excerpt)

Public input: seed=7, jobs=6, producers=2, consumers=2, capacity=2, delay_ms=0.
Initially the queue is empty and occupancy is zero. The leftmost record is the head.

| Actor | Event | Job | Queue afterward | Occupancy | Result |
|---|---|---:|---|---:|---:|
| P0 | ENQ | 1 | [1] | 1 | - |
| P1 | ENQ | 2 | [1, 2] | 2 | - |
| C0 | DEQ | 1 | [2] | 1 | - |
| C1 | DEQ | 2 | [] | 0 | - |
| C1 | DONE | 2 | [] | 0 | 757 |
| C0 | DONE | 1 | [] | 0 | 457 |
