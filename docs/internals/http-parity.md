# The wire: p4 against legacy

What legacy deCONZ writes and answers on the wire, what p4 does, and the test that holds
it, row by row, as `interview-parity.md` and `binding-parity.md` keep theirs. A client
sees the REST API and the WebSocket as legacy's, so a row where p4 does otherwise is
marked **deviation**, with why; one not built yet **open**. Legacy is de_web
`ebb7216` and deCONZ `d35ca41`. 2026-11-18. The plan behind it is `http-plan.md`.

## JSON

Legacy's `Json::serialize` (`json.cpp`) of a `QVariant`; p4's `src/json/json_out.h`.

| Legacy | p4 | Held by |
| --- | --- | --- |
| An object's keys in a QMap's order of QString keys, by UTF-16 code units | the same; a key out of that order, or twice, refused | `unit.json_out` keys, 68 cases |
| Text as `QString::fromUtf8` reads it: a leading byte order mark dropped, every octet of an ill-formed sequence a U+FFFD | the same | `unit.json_out` strings, 285 cases |
| `\\ \" \b \f \n \r \t` escaped, `/` and U+2028 not | the same | `unit.json_out` |
| Any other control, NUL among them, written as it is | **Deviation:** `\u00xx`. Legacy's text then is no JSON that a strict parser (JavaScript's `JSON.parse`, Python's `json`) takes, so no client can have relied on it | `unit.json_out`, `fuzz.json_out` |
| A double in fixed notation, the fewest digits that read back, never an exponent; -0 as `0` | the same | `unit.json_out` doubles, 380 cases |
| NaN as `nan`, the infinities as `inf` and `-inf` | **Deviation:** `null`, as JavaScript's `JSON.stringify` writes them; legacy's is no JSON | `unit.json_out`, `fuzz.json_out` |
| No space after `:` or `,` | the same | `unit.json_out` |

## HTTP and WebSocket

Legacy's request handling (`http-plan.md` §1, its row of requests); p4's
`src/http/http_parse.h` and `http_answer.h`. Rows still to come with the connection
machine and the routes are marked open.

| Legacy | p4 | Held by |
| --- | --- | --- |
| A head found by peeking for CRLFCRLF in 8 KB, 2048 octets or more refused with 431 | **Deviation:** 8192 octets and 64 fields, more refused with 431; a proxy's own fields make 2048 short. A lone LF also ends a line, as RFC 9112 lets a server | `unit.http_parse`, `fuzz.http_parse` |
| `HttpHead` and `HttpOptions` both 6, so a HEAD gets the CORS preflight answer | **Deviation:** HEAD is HEAD (its routes come with the REST API: open) | `unit.http_parse` |
| No chunked body, no `Expect` | **Deviation:** `Expect: 100-continue` answered with 100 before the body; a body of Content-Length up to 16 KiB less the head, more 413; a chunked body 501 for now (its reader comes with the REST API's writes: open); another coding 501; both a length and a coding 400, as RFC 9112 asks against smuggling | `unit.http_parse`, `unit.http_conn` |
| A pipelined request swallowed into the body of the one before | **Deviation:** a head ends where it ends, and the next is read once the answer before it is sent, so answers keep the requests' order | `unit.http_parse`, `unit.http_conn` |
| Kept alive, 10 s idle | the same: 10 s for a whole head and between requests, from the state's start, an octet not restarting it; 30 s for a body and for sending an answer; a head or body late 408, an idle connection closed without a word | `unit.http_conn`, `fuzz.http_conn` |
| A malformed request a bare status line and a close | the status with `Content-Length: 0` and `Connection: close`; 400, 431, 501 and 505 as the reader says | `unit.http_parse` |
| `QWebSocketServer`'s handshake: any path, any version it knows | **Deviation:** RFC 6455 §4.2 checked here: version 13 or 426 with `Sec-WebSocket-Version: 13`, a key of 16 octets or 400; the path the handler's to take (101) or refuse. No Origin check, as legacy | `unit.http_ws`, `integration.http_actor` |
| Incoming messages ignored; Qt's frames as Qt reads them | the same, read and left; a frame RFC 6455 forbids (unmasked, a continuation of nothing, a reserved bit, a broken close) closed with 1002, one past 16 KiB with 1009; a ping answered, a close given back | `unit.http_conn`, `fuzz.http_conn` |
| No server ping; a socket buffered without bound | **Deviation:** a ping after 30 s idle, which keeps a proxy's socket open; an event that must arrive queued per socket in 16 KiB, a socket whose queue is full closed with 1008 and counted; one that replaces the last sent as the newest only, so a slow reader skips and holds no other back; a socket that takes no frame in 30 s gone | `unit.http_ring`, `unit.http_events`, `unit.http_conn`, `integration.http_actor` |
