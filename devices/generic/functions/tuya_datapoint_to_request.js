// A Tuya data request (cluster 0xEF00, command 0x00) setting datapoint Param.dpid to the
// item's value, Param.value, the result of the item's eval, as legacy deCONZ's
// writeTuyaData writes one (device_access_fn.cpp). Legacy takes an item only with an
// eval, a script never, and a dt of bool (0x10), signed 32-bit (0x2b), enum (0x30) or a
// bitmap of 8, 16 or 32 bits (0x18, 0x19, 0x1b); and no value it cannot hold, undefined or
// null. Its payload is big-endian: a 16-bit sequence number, the datapoint's id, its Tuya
// type, its 16-bit length and its value, a number rounded as Qt's QVariant rounds one, a
// bool 0 or 1, a string read as a number, and cut to the value's octets. The result is the
// payload as hex text, undefined for a write legacy does not make.

var dt = Param.dt;
var value = Param.value;
var payload;
var tuya, octets, n, i, hex;

if (Param.eval !== undefined && Param.dpid !== undefined && Param.dpid >= 0 && Param.dpid <= 255 &&
    value !== undefined && value !== null) {

    if (dt == 0x10) {
        tuya = 1; octets = 1;
    } else if (dt == 0x2b) {
        tuya = 2; octets = 4;
    } else if (dt == 0x30) {
        tuya = 4; octets = 1;
    } else if (dt == 0x18) {
        tuya = 5; octets = 1;
    } else if (dt == 0x19) {
        tuya = 5; octets = 2;
    } else if (dt == 0x1b) {
        tuya = 5; octets = 4;
    }

    if (tuya !== undefined) {
        n = Number(value);

        if (isNaN(n)) {
            n = 0;
        } else if (n >= 0) {
            n = Math.floor(n + 0.5);
        } else {
            n = -Math.floor(-n + 0.5);
        }

        // two's complement, the value's octets alone
        if (n < 0) {
            n = n + 0x100000000;
        }

        payload = '';
        hex = (Param.sequence & 0xffff).toString(16);
        payload += hex.padStart(4, '0');
        payload += Param.dpid.toString(16).padStart(2, '0');
        payload += tuya.toString(16).padStart(2, '0');
        payload += octets.toString(16).padStart(4, '0');

        for (i = octets - 1; i >= 0; i--) {
            payload += (Math.floor(n / Math.pow(256, i)) % 256).toString(16).padStart(2, '0');
        }
    }
}

payload
