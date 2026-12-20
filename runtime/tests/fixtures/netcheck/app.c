#include "deck.h"

static int eq(const char* a, const char* b) { return deck_compare(a, b) == 0; }

int main(void) {
  const char get[] = "GET http://fixture/hello.txt\n";
  if (dsn_wifi_connect() != 0) return 1;

  uint8_t resp[128];
  const char req[] = "GET http://fixture/hello.txt\nAccept: text/plain\n";
  int n = dsn_net_request(req, (uint32_t)(sizeof req - 1), 0, 0, resp, (uint32_t)sizeof resp);
  if (n != 4 + 19) return 2;
  if (resp[0] != 200 || resp[1] != 0 || resp[2] != 0 || resp[3] != 0) return 3;
  char body[32];
  deck_memcpy(body, resp + 4, 19);
  body[19] = '\0';
  if (!eq(body, "hello from fixture\n")) return 4;

  // TOO_BIG leaves the response buffer untouched.
  for (unsigned i = 0; i < sizeof resp; ++i) resp[i] = 0xAA;
  if (dsn_net_request(req, (uint32_t)(sizeof req - 1), 0, 0, resp, 8) != DSN_ERR_TOO_BIG) return 5;
  for (unsigned i = 0; i < sizeof resp; ++i) {
    if (resp[i] != 0xAA) return 6;
  }

  // Refused requests send nothing.
  const char bad_url[] = "GET http://fixture/a b\n";
  if (dsn_net_request(bad_url, (uint32_t)(sizeof bad_url - 1), 0, 0, resp, (uint32_t)sizeof resp) !=
      DSN_ERR_INVALID)
    return 7;
  const char bad_header[] = "GET http://fixture/hello.txt\nHost: fixture\n";
  if (dsn_net_request(bad_header, (uint32_t)(sizeof bad_header - 1), 0, 0, resp, (uint32_t)sizeof resp) !=
      DSN_ERR_INVALID)
    return 8;

  const uint32_t dest_len = (uint32_t)(sizeof "/app/saved.txt" - 1);
  if (dsn_fetch_to_sd(get, (uint32_t)(sizeof get - 1), "/app/saved.txt", dest_len) != 19) return 9;

  const char denied[] = "GET http://fixture/status/403\n";
  if (dsn_fetch_to_sd(denied, (uint32_t)(sizeof denied - 1), "/app/saved.txt", dest_len) != DSN_ERR_DENIED)
    return 10;

  const char missing[] = "GET http://fixture/missing.bin\n";
  if (dsn_fetch_to_sd(missing, (uint32_t)(sizeof missing - 1), "/app/saved.txt", dest_len) != DSN_ERR_IO) return 11;
  char back[32];
  if (dsn_fs_read("/app/saved.txt", 14, back, (uint32_t)sizeof back) != 19) return 12;
  back[19] = '\0';
  if (!eq(back, "hello from fixture\n")) return 13;

  if (dsn_fetch_to_sd(get, (uint32_t)(sizeof get - 1), "/.crosspoint/wifi.json", 20) != DSN_ERR_DENIED) return 14;
  if (dsn_fetch_to_sd(get, (uint32_t)(sizeof get - 1), "/books/../x", 10) != DSN_ERR_INVALID) return 15;

  dsn_text_box(0, 0, dsn_screen_width(), dsn_line_height(DSN_FONT_BODY), "net ok", 6, DSN_FONT_BODY,
               DSN_ALIGN_CENTER, 1, 0);
  dsn_refresh();
  return 0;
}
