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

Open: the rows come with the http actor's steps (`http-plan.md` §5 lists what is known
to differ).
