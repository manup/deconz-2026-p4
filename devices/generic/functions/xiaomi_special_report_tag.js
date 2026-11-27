// The element of a Xiaomi special report that Param.idx tags, as legacy deCONZ's
// parseXiaomiSpecial and parseXiaomiZclTag find it (device_access_fn.cpp): a report of
// Basic or of Lumi's cluster 0xFCC0, from the function's endpoint, any by default. The
// frame's first special attribute is walked: 0xFF01 a character string of tagged
// elements, 0xFF02 a structure whose elements are tagged by their index from 0 (all 0
// when its count is 0), 0x00F7 an octet string of tagged elements. An attribute before
// it is skipped only when it is a character string. Attr gets the element's tag and its
// value as legacy's Attr.val gives a value of its type.

var size = ZclFrame.payloadSize;
var pos = 0;
var special = 0;
var indexed = false;
var tag = 0;
var found = false;
var id, type, skip, length;

if (ZclFrame.cmd == 0x0a && size > 0 && (ClusterId == 0x0000 || ClusterId == 0xfcc0) &&
    (Param.ep === undefined || Param.ep == 0xff || Param.ep == SrcEp)) {

    // a read past the end ends the walk with none, as legacy's stream at its end
    while (special == 0 && pos < size) {
        if (pos + 3 > size) {
            pos = -1;
            break;
        }

        id = ZclFrame.at(pos) | (ZclFrame.at(pos + 1) << 8);
        type = ZclFrame.at(pos + 2);
        pos += 3;
        skip = 0;

        if (type == 0x42 || type == 0x41) {
            if (pos >= size) {
                pos = -1;
                break;
            }
            skip = ZclFrame.at(pos);
            pos += 1;
        }

        if (id == 0xff01 && type == 0x42) {
            special = id;
        } else if (id == 0xff02 && type == 0x4c) {
            special = id;
            if (pos + 2 > size) {
                pos = -1;
                break;
            }
            indexed = (ZclFrame.at(pos) | (ZclFrame.at(pos + 1) << 8)) != 0;
            pos += 2;
        } else if (id == 0x00f7 && type == 0x41) {
            special = id;
        }

        // an octet string, or any other type, is not skipped; a string's skip stops at the end
        if (type == 0x42 && special != 0xff01) {
            if (skip < size - pos) {
                pos += skip;
            } else {
                pos = size;
            }
        }
    }

    while (pos >= 0 && pos < size && special != 0 && !found) {
        if (special != 0xff02) {
            tag = ZclFrame.at(pos);
            pos += 1;
        }

        if (pos >= size) {
            break;
        }

        type = ZclFrame.at(pos);
        pos += 1;
        length = ZclFrame.length(pos, type);

        if (length == 0) {
            break;
        }

        if (tag == Param.idx) {
            Attr.id = tag;
            Attr.val = ZclFrame.value(pos, type);
            found = true;
        } else {
            pos += length;

            if (indexed) {
                tag++;
            }
        }
    }
}

found
