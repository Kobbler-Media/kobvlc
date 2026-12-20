// A TS section longer than 4093 bytes must not stay behind for later packets to grow. The
// libdvbpsi in VLC's contribs returns on one without dropping it; this stands in for that.
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <dvbpsi/dvbpsi.h>
#include "ts_dvbpsi_push.h"

enum { SECTION_MAX = 4096 };
static bool oversized;

bool dvbpsi_packet_push(dvbpsi_t *handle, uint8_t *packet) {
    (void) packet;
    dvbpsi_decoder_t *decoder = handle->p_decoder;
    if (decoder->p_current_section == NULL) {
        decoder->p_current_section = calloc(1, sizeof(dvbpsi_psi_section_t));
        decoder->p_current_section->p_data = calloc(1, SECTION_MAX);
        decoder->p_current_section->p_payload_end = decoder->p_current_section->p_data;
        decoder->b_complete_header = false;
    }
    dvbpsi_psi_section_t *section = decoder->p_current_section;
    if (decoder->b_complete_header) return true;
    section->p_payload_end += oversized ? 3 : 1;
    decoder->b_complete_header = !oversized && section->p_payload_end - section->p_data == 3;
    return !oversized;
}

void dvbpsi_DeletePSISections(dvbpsi_psi_section_t *section) {
    free(section->p_data);
    free(section);
}

int main(void) {
    dvbpsi_decoder_t decoder = {0};
    dvbpsi_t handle = { .p_decoder = &decoder };
    const uint8_t packet[188] = { 0x47 };

    oversized = true;
    for (int i = 0; i < 2000; i++) {
        ts_dvbpsi_packet_push(&handle, packet);
        dvbpsi_psi_section_t *section = decoder.p_current_section;
        if (section != NULL && section->p_payload_end - section->p_data > 3) {
            fprintf(stderr, "ts-section-test: an oversized section kept growing\n");
            return 1;
        }
    }

    oversized = false;
    for (int i = 0; i < 4; i++) ts_dvbpsi_packet_push(&handle, packet);
    if (decoder.p_current_section == NULL || !decoder.b_complete_header) {
        fprintf(stderr, "ts-section-test: a section arriving in pieces was dropped\n");
        return 1;
    }
    dvbpsi_DeletePSISections(decoder.p_current_section);
    puts("ts-section-test: ok");
    return 0;
}
