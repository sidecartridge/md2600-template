/**
 * File: fetch.h
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: A file from the network into a buffer, over http or https, one
 * at a time and from the main loop: nothing here waits for it, but a https
 * server's first answer takes the processor for a while (docs/network.md).
 *
 *   static uint8_t level[2048];
 *   going = fetch_start("https://example.com/level1", level, sizeof(level));
 *
 *   if (going && fetch_poll() != FETCH_GOING) {
 *     going = false;
 *     if (vcsromFetch.state == FETCH_DONE) use(level, vcsromFetch.bytes);
 *   }
 *
 * With the network joined (wifi.h), whose poll moves it.
 */

#ifndef FETCH_H
#define FETCH_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
  FETCH_IDLE = 0,
  FETCH_GOING,
  FETCH_DONE,     // vcsromFetch.bytes in the buffer, whole if there is a total
  FETCH_BAD_URL,  // this one, or the one that a server sent it to
  FETCH_NO_HOST,  // nobody has that name
  FETCH_NO_ANSWER,  // or no memory left while an encrypted one starts
  FETCH_REFUSED,    // vcsromFetch.status: 404 and the like
  FETCH_TOO_BIG,    // for the buffer
  FETCH_CUT,        // it ended before its end
  FETCH_FAILED,     // no memory, too many redirects, or sent in chunks
} FetchState;

// Read over SWD.
typedef struct {
  uint32_t state;   // FetchState
  uint32_t bytes;   // so far
  uint32_t total;   // as the server says; 0 when it does not, and then a file
                    // cut short is FETCH_DONE too
  uint32_t status;  // the server's: 200, 404...
  uint32_t redirects;  // followed
  uint32_t tookMs;     // the last one that ended
} FetchStats;
extern volatile FetchStats vcsromFetch;

// Ask for `url`, whose bytes go in `buffer`: it is the fetch's until the state
// is not FETCH_GOING. False, with nothing changed, when another one goes on.
bool fetch_start(const char* url, void* buffer, uint32_t size);

// How it goes. On every turn of the main loop, after wifi_poll(). How a file
// ended stays until the next fetch_start().
FetchState fetch_poll(void);

// The state in a few words, for the TV.
const char* fetch_says(FetchState state);

#endif  // FETCH_H
