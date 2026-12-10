#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
typedef struct { long retryAfter; } Req;
#include "retry_extract.h" /* extracted by run.sh from src/core/net.c: the real retry_after_note */
static int fails, checks;
#define CASE(hdr, want) do { Req r; r.retryAfter = -1; retry_after_note(&r, hdr); checks++; if (r.retryAfter != (want)) { fails++; printf("FAIL %s -> %ld, want %ld\n", hdr, r.retryAfter, (long)(want)); } } while (0)
int main(void) {
  CASE("Retry-After: 120\r\n", 120);
  CASE("Retry-After:   45 \r\n", 45);
  CASE("Retry-After: 60abc\r\n", -1);
  CASE("Retry-After: 99999999999999999999\r\n", 86400);
  CASE("Retry-After: -99999999999999999999\r\n", -1);
  CASE("Retry-After: 0\r\n", -1);
  CASE("Retry-After: -5\r\n", -1);
  CASE("Retry-After: \r\n", -1);
  CASE("Retry-After: Wed, 21 Oct 2015 07:28:00 GMT\r\n", -1);
  CASE("Retry-After: 86401\r\n", 86400);
  CASE("Retry-After: 60", 60);
  CASE("Retry-After:3600\r\n", 3600);
  if (fails) printf("%d of %d checks failed\n", fails, checks); else printf("all ok (%d checks)\n", checks);
  return fails != 0;
}
