// The datapoint Param.dpid of a Tuya data report, response or status search (cluster
// 0xEF00, commands 0x02, 0x01 and 0x06), as legacy deCONZ's parseTuyaData walks one
// (device_access_fn.cpp). Its payload is big-endian: a 16-bit sequence number, then
// datapoints, each its id, its type, a 16-bit length and its value. Legacy takes an
// item only with an eval, a script never. Its walk is kept as it is: a raw datapoint's
// value is not skipped, so what follows is read from inside it; a bitmap of a length
// other than 1, 2 or 4 is read as nothing, keeping the kind the datapoint before it
// had; a string, or a type it does not know, ends the frame; a value cut short reads as
// 0 and ends the walk, as Qt's QDataStream reads one. Attr gets the datapoint's id and
// its value, a bool for a bool, a number else; of the id's datapoints in the frame the
// last, whose eval legacy runs last.

var size = ZclFrame.payloadSize;
var pos = 2;
var found = false;
var kind = 'none';
var stop = false;
var dpid, type, length, value, want, i;

if (ClusterId == 0xef00 && (ZclFrame.cmd == 0x02 || ZclFrame.cmd == 0x01 || ZclFrame.cmd == 0x06) &&
    Param.eval !== undefined && Param.dpid !== undefined && size >= 2) {

    while (!stop && pos + 4 <= size) {
        dpid = ZclFrame.at(pos);
        type = ZclFrame.at(pos + 1);
        length = ZclFrame.at(pos + 2) * 256 + ZclFrame.at(pos + 3);
        pos += 4;
        value = 0;
        want = 0;

        if (type == 0x00) {          // raw: its value not read
            kind = 'raw';
        } else if (type == 0x01) {   // bool
            want = 1;
            kind = 'bool';
        } else if (type == 0x04) {   // enum
            want = 1;
            kind = 'number';
        } else if (type == 0x02) {   // value, signed 32-bit
            want = 4;
            kind = 'signed';
        } else if (type == 0x05) {   // bitmap of 1, 2 or 4 octets
            if (length == 1 || length == 2 || length == 4) {
                want = length;
                kind = 'number';
            }
        } else {                     // a string, or a type not known: the frame ends
            stop = true;
        }

        if (want > 0 && pos + want > size) {
            pos = size;
        } else if (want > 0) {
            for (i = 0; i < want; i++) {
                value = value * 256 + ZclFrame.at(pos + i);
            }
            pos += want;
        }

        if (kind == 'signed' && value >= 0x80000000) {
            value -= 0x100000000;
        }

        if (!stop && dpid == Param.dpid) {
            Attr.id = dpid;

            if (kind == 'bool') {
                Attr.val = value != 0;
            } else if (kind == 'raw') {
                Attr.val = '';
            } else if (kind == 'none') {
                Attr.val = undefined;
            } else {
                Attr.val = value;
            }

            found = true;
        }
    }
}

found
