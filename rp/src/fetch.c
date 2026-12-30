/**
 * File: fetch.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: A file from the network (see fetch.h), on lwIP's http client.
 * Its callbacks only take notes: fetch_poll() ends a connection and starts the
 * next one, when lwIP is not in the middle of it and the memory of an encrypted
 * one is free again. The rule is Booster's (booster/src/appmngr.c at 4746234),
 * and so is the encryption's set-up: one for every connection, with the
 * host's name in each (booster/src/httpc/httpc.c, from the Pico SDK's
 * examples).
 */

#include "include/fetch.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "include/httphdr.h"
#include "include/urlparse.h"
#include "lwip/altcp_tcp.h"
#include "lwip/altcp_tls.h"
#include "lwip/apps/http_client.h"
#include "mbedtls/ssl.h"
#include "pico/stdlib.h"

#define HEADERS_MAX 4096U  // a redirect's address alone may be 1 KB
#define REDIRECTS_MAX 5U
#define HTTP_PORT 80U
#define HTTPS_PORT 443U
#define STATUS_OK 200U
#define STATUS_REDIRECT 300U
#define STATUS_WRONG 400U
#define NUMBER_MAX 24U
#define US_PER_MS 1000
#define DECIMAL 10

volatile FetchStats vcsromFetch;

static uint8_t* into;
static uint32_t room;
static absolute_time_t began;
// Where the file is, as far as is known.
static url_components_t __uninitialized_ram(place);
static char __uninitialized_ram(headers)[HEADERS_MAX];
static char __uninitialized_ram(next)[sizeof(place.uri)];

// What the callbacks leave for fetch_poll().
static FetchState outcome;  // FETCH_GOING until something decides it
static bool moved;          // the server sent it to `next`
static bool over;           // the connection is no more

static struct altcp_pcb* live;  // the connection, while there is one

static void decide(FetchState state) {
  if (outcome == FETCH_GOING) outcome = state;
}

static struct altcp_pcb* plainConnection(void* arg, uint8_t type) {
  live = altcp_tcp_alloc(arg, type);
  return live;
}

static struct altcp_pcb* secureConnection(void* config, uint8_t type) {
  struct altcp_pcb* const made = altcp_tls_alloc(config, type);
  if (made != NULL &&
      mbedtls_ssl_set_hostname(altcp_tls_context(made), place.host) != 0) {
    altcp_abort(made);
    return NULL;
  }
  live = made;
  return made;
}

// How long the file is, when the server says it: lwIP finds the header only as
// "Content-Length: ", and a server may write it in small letters.
static void measured(void) {
  char number[NUMBER_MAX];
  if (!httphdr_find(headers, "Content-Length:", number, sizeof(number))) return;
  char* end = NULL;
  const unsigned long total = strtoul(number, &end, DECIMAL);
  if (end == number) {
    decide(FETCH_FAILED);
  } else if (total > room) {
    decide(FETCH_TOO_BIG);
  } else if (total == 0U) {
    decide(FETCH_DONE);  // an empty file
  }
  vcsromFetch.total = (uint32_t)total;
}

// The server's first words.
static err_t answered(httpc_state_t* connection, void* arg, struct pbuf* first,
                      u16_t length, u32_t total) {
  (void)connection;
  (void)arg;
  (void)total;
  if (length >= sizeof(headers)) {
    decide(FETCH_FAILED);
    return ERR_OK;
  }
  headers[pbuf_copy_partial(first, headers, length, 0)] = '\0';
  const char* const status = strchr(headers, ' ');
  vcsromFetch.status =
      status != NULL ? (uint32_t)strtoul(status, NULL, DECIMAL) : 0U;
  if (vcsromFetch.status >= STATUS_REDIRECT &&
      vcsromFetch.status < STATUS_WRONG &&
      httphdr_find(headers, "Location:", next, sizeof(next))) {
    moved = true;
  } else if (vcsromFetch.status != STATUS_OK) {
    decide(FETCH_REFUSED);
  } else if (httphdr_is_chunked(headers)) {
    decide(FETCH_FAILED);
  } else {
    measured();
  }
  return ERR_OK;
}

static err_t received(void* arg, struct altcp_pcb* from, struct pbuf* data,
                      err_t error) {
  (void)arg;
  (void)error;
  if (data == NULL) return ERR_OK;
  if (!moved && outcome == FETCH_GOING) {
    if (data->tot_len > room - vcsromFetch.bytes) {
      decide(FETCH_TOO_BIG);
    } else {
      vcsromFetch.bytes +=
          pbuf_copy_partial(data, into + vcsromFetch.bytes, data->tot_len, 0);
      if (vcsromFetch.bytes == vcsromFetch.total) decide(FETCH_DONE);
    }
  }
  altcp_recved(from, data->tot_len);
  pbuf_free(data);
  return ERR_OK;
}

static void finished(void* arg, httpc_result_t result, u32_t length,
                     u32_t status, err_t error) {
  (void)arg;
  (void)length;
  (void)status;
  (void)error;
  live = NULL;
  over = true;
  if (moved) return;
  switch (result) {
    case HTTPC_RESULT_OK:
    case HTTPC_RESULT_ERR_CONTENT_LEN:  // by lwIP's reading of the length
      decide(vcsromFetch.total != 0U && vcsromFetch.bytes != vcsromFetch.total
                 ? FETCH_CUT
                 : FETCH_DONE);
      break;
    case HTTPC_RESULT_ERR_HOSTNAME:
      decide(FETCH_NO_HOST);
      break;
    case HTTPC_RESULT_ERR_MEM:
      decide(FETCH_FAILED);
      break;
    default:
      decide(vcsromFetch.status != 0U ? FETCH_CUT : FETCH_NO_ANSWER);
      break;
  }
}

static bool ask(void) {
  static httpc_connection_t settings = {.headers_done_fn = answered,
                                        .result_fn = finished};
  static altcp_allocator_t plain = {.alloc = plainConnection};
  static altcp_allocator_t secure = {.alloc = secureConnection};
  const bool encrypted = strcasecmp(place.protocol, "https") == 0;
  if (encrypted && secure.arg == NULL) {
    // One for all the connections, never given back.
    secure.arg = altcp_tls_create_config_client(NULL, 0);
    if (secure.arg == NULL) return false;
  }
  settings.altcp_allocator = encrypted ? &secure : &plain;
  const uint16_t usual = encrypted ? HTTPS_PORT : HTTP_PORT;
  return httpc_get_file_dns(place.host, place.port != 0U ? place.port : usual,
                            place.uri, &settings, received, NULL,
                            NULL) == ERR_OK;
}

static void go(bool known) {
  moved = false;
  over = false;
  vcsromFetch.status = 0;
  if (!known || (strcasecmp(place.protocol, "https") != 0 &&
                 strcasecmp(place.protocol, "http") != 0)) {
    decide(FETCH_BAD_URL);
    over = true;
  } else if (!ask()) {
    decide(FETCH_FAILED);
    live = NULL;
    over = true;
  }
}

// `next` as a server may write it: whole, without its "https:", from the host's
// root, beside the file that was asked for, or only another query for it.
static bool follow(void) {
  next[strcspn(next, "#")] = '\0';
  if (strncmp(next + strcspn(next, ":/?"), "://", 3) == 0) {
    return urlparse_parse(next, &place) == 0;
  }
  if (strncmp(next, "//", 2) == 0) {
    (void)snprintf(headers, sizeof(headers), "%s:%s", place.protocol, next);
    return urlparse_parse(headers, &place) == 0;
  }
  char* beside = place.uri;
  if (next[0] == '?') {
    beside += strcspn(beside, "?");
  } else if (next[0] != '/') {
    beside[strcspn(beside, "?")] = '\0';
    char* const slash = strrchr(beside, '/');
    if (slash != NULL) beside = slash + 1;
  }
  const size_t left = sizeof(place.uri) - (size_t)(beside - place.uri);
  return snprintf(beside, left, "%s", next) < (int)left;
}

bool fetch_start(const char* url, void* buffer, uint32_t size) {
  if (vcsromFetch.state == (uint32_t)FETCH_GOING) return false;
  into = buffer;
  room = size;
  began = get_absolute_time();
  outcome = FETCH_GOING;
  vcsromFetch.bytes = 0;
  vcsromFetch.total = 0;
  vcsromFetch.redirects = 0;
  vcsromFetch.state = FETCH_GOING;
  go(urlparse_parse(url, &place) == 0);
  return true;
}

FetchState fetch_poll(void) {
  if (live != NULL && (moved || outcome != FETCH_GOING)) {
    altcp_abort(live);  // which calls finished()
  }
  if (vcsromFetch.state == (uint32_t)FETCH_GOING && over) {
    if (moved && vcsromFetch.redirects < REDIRECTS_MAX) {
      vcsromFetch.redirects++;
      go(follow());
    } else {
      if (moved) decide(FETCH_FAILED);
      vcsromFetch.tookMs =
          (uint32_t)(absolute_time_diff_us(began, get_absolute_time()) /
                     US_PER_MS);
      vcsromFetch.state = outcome;
    }
  }
  return (FetchState)vcsromFetch.state;
}

const char* fetch_says(FetchState state) {
  static const char* const says[] = {[FETCH_IDLE] = "Nothing asked for",
                                     [FETCH_GOING] = "On its way",
                                     [FETCH_DONE] = "Here it is",
                                     [FETCH_BAD_URL] = "Not an address",
                                     [FETCH_NO_HOST] = "Nobody has that name",
                                     [FETCH_NO_ANSWER] = "No answer",
                                     [FETCH_REFUSED] = "The server says no",
                                     [FETCH_TOO_BIG] = "Too big",
                                     [FETCH_CUT] = "It ended half way",
                                     [FETCH_FAILED] = "It failed"};
  return says[state];
}
