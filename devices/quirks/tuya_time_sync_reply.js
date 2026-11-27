// The coordinator's answer to a Tuya time sync request (cluster 0xEF00, command 0x24), as
// legacy deCONZ's handleTuyaTimeSyncRequest makes it (tuya.cpp): big-endian, the request's
// 16-bit sequence number, its first two payload octets (0 when it has fewer), then UTC and
// local time, each seconds since 1970 (Param.utc, Param.local, the zone's offset at now
// added). The result is the payload as hex text.

var size = ZclFrame.payloadSize;
var sequence = 0;
var payload = '';
var values = [Param.utc, Param.local];
var i, n;

if (size >= 2) {
    sequence = ZclFrame.at(0) * 256 + ZclFrame.at(1);
}

payload += sequence.toString(16).padStart(4, '0');

for (i = 0; i < values.length; i++) {
    n = values[i];

    // as a 32-bit field holds it
    if (n < 0) {
        n += 0x100000000;
    }

    payload += Math.floor(n % 0x100000000).toString(16).padStart(8, '0');
}

payload
