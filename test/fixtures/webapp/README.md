# The web app's snapshot

`snapshot.json` is what p4 writes for `GET /stats` (`src/webapp/stats_json.h`) from the
fixed inputs of `test/unit/stats_json_test.c`: four sources, one not answered, one an
allocator's and one never reported, two devices, a network up. `unit.stats_json`
requires p4's text octet for octet, and `webapp.js` (`webapp/test/state.test.js`) reads the same file, so the
page and the program agree on its shape. When the shape changes, both change with it:
the unit test prints what it wrote, which becomes the file.
