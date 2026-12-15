#include "frame.h"

// Keep the same SEQ and payload through every retry, even after a speed change.
static bool send_with_retry(proto_tx_t *tx, proto_type_t type, const uint8_t *data, uint16_t len)
{
    for (unsigned attempt = 0; attempt <= PROTO_MAX_RETRIES; attempt++) {
        tx_frame_res_t result = send_frame(tx, type, tx->next_seq, data, len);
        if (result == TX_FRAME_ACKED) {
            adapt_on_ack(&tx->adapt);
            tx->stats.frames_acked++;
            return true;
        }

        adapt_on_error(&tx->adapt, result == TX_FRAME_TIMEOUT);
        if (type == PROTO_TYPE_DATA) {
            tx->stats.retransmissions++;
            if (tx->adapt.state == ADAPT_LINK_DOWN) break;
        }
    }
    return false;
}

bool proto_tx_sync_session(proto_tx_t *tx)
{
    static const uint8_t probe[] = {0xAA, 0x55, 0xCC, 0x33, 0xF0, 0x0F, 0xA5, 0x5A};
    tx->next_seq = 0;
    return send_with_retry(tx, PROTO_TYPE_PROBE, probe, sizeof(probe));
}

size_t proto_tx_send_buffer(proto_tx_t *tx, const uint8_t *data, size_t len)
{
    if (!data || !len) return 0;

    size_t offset = 0;
    while (offset < len) {
        uint16_t limit = adapt_get_profile(tx->adapt.level)->max_payload;
        uint16_t chunk = len - offset > limit ? limit : (uint16_t)(len - offset);
        if (!send_with_retry(tx, PROTO_TYPE_DATA, data + offset, chunk)) break;
        tx->next_seq++;
        offset += chunk;
    }
    return offset;
}
