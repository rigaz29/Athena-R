#ifndef COLLECTION_STALL_LOG_H
#define COLLECTION_STALL_LOG_H
/* Watches *presented: when no picture has come for COLLECTION_STALL_MS (300; 0: off), the log gets the time and where every
 * thread is, again after 1 and 3 s. Gaps from 100 ms and stretches under 57 pictures a second get a line. tools/stalls.py puts names to the addresses. */
void collection_stall_log_start(volatile long* presented);
#endif
