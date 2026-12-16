#include <Arduino.h>
#include "Adafruit_TinyUSB.h" // imports 'Serial'
#include <constants.h>
#include <config.h>

// tag emulation of mifare ultralight ev1 128-byte user memory (MF0UL21 variant)

uint8_t rx_buf[164] __attribute__((aligned(4))); // must be at least 164 bytes for FAST_READ to be able to return all memory (41 pages * 4 bytes each)
uint8_t tx_buf[256] __attribute__((aligned(4)));

volatile uint8_t last_unknown_cmd = 0;
volatile bool has_unknown_cmd = false;

// authentication state; resets automatically when phone leaves RF field
volatile bool is_authenticated = false;
volatile uint8_t failed_auth_count = 0;

// non-writeable addresses: 0x00, 0x01 (uid), 0x27 (pwd), 0x28 (pack)
bool is_writeable_page(uint8_t page) {
        return page >= 2 && page <= 38;
}

// see FAST_READ in datasheet
bool is_valid_page_range(uint8_t start_page, uint8_t end_page) {
        return start_page >= 0 && start_page <= TOTAL_PAGES - 1  && end_page >= 0 && end_page <= TOTAL_PAGES - 1 && end_page >= start_page;
}

void send_bytes(const uint8_t* data, uint16_t len) {
        memcpy(tx_buf, data, len);
        // Enable hardware CRC-A + parity + SOF for normal multi-byte responses
        NRF_NFCT -> TXD.FRAMECONFIG = (NFCT_TXD_FRAMECONFIG_PARITY_Parity << NFCT_TXD_FRAMECONFIG_PARITY_Pos) |
                                      (NFCT_TXD_FRAMECONFIG_SOF_SoF << NFCT_TXD_FRAMECONFIG_SOF_Pos) |
                                      (NFCT_TXD_FRAMECONFIG_CRCMODETX_CRC16TX << NFCT_TXD_FRAMECONFIG_CRCMODETX_Pos);

        NRF_NFCT -> PACKETPTR = (uint32_t)tx_buf;
        NRF_NFCT -> TXD.AMOUNT = (len << NFCT_TXD_AMOUNT_TXDATABYTES_Pos) | (0 << NFCT_TXD_AMOUNT_TXDATABITS_Pos);
        NRF_NFCT -> TASKS_STARTTX = 1;
}

void send_ACK() {
        tx_buf[0] = ACK;
        // Disable hardware CRC-A (NoCRCTX) for 4-bit ACK, keep parity + SOF
        NRF_NFCT -> TXD.FRAMECONFIG = (NFCT_TXD_FRAMECONFIG_PARITY_Parity << NFCT_TXD_FRAMECONFIG_PARITY_Pos) |
                                      (NFCT_TXD_FRAMECONFIG_SOF_SoF << NFCT_TXD_FRAMECONFIG_SOF_Pos) |
                                      (NFCT_TXD_FRAMECONFIG_CRCMODETX_NoCRCTX << NFCT_TXD_FRAMECONFIG_CRCMODETX_Pos);

        NRF_NFCT -> PACKETPTR = (uint32_t)tx_buf;
        NRF_NFCT -> TXD.AMOUNT = (0 << NFCT_TXD_AMOUNT_TXDATABYTES_Pos) | (4 << NFCT_TXD_AMOUNT_TXDATABITS_Pos);
        NRF_NFCT -> TASKS_STARTTX = 1;
}

void send_NACK(uint8_t nackCode = 0x00) {
        tx_buf[0] = nackCode & 0x0F; // 4-bit NACK nibble
        // Disable hardware CRC-A (NoCRCTX) for 4-bit NACK
        NRF_NFCT -> TXD.FRAMECONFIG = (NFCT_TXD_FRAMECONFIG_PARITY_Parity << NFCT_TXD_FRAMECONFIG_PARITY_Pos) |
                                      (NFCT_TXD_FRAMECONFIG_SOF_SoF << NFCT_TXD_FRAMECONFIG_SOF_Pos) |
                                      (NFCT_TXD_FRAMECONFIG_CRCMODETX_NoCRCTX << NFCT_TXD_FRAMECONFIG_CRCMODETX_Pos);

        NRF_NFCT -> PACKETPTR = (uint32_t)tx_buf;
        NRF_NFCT -> TXD.AMOUNT = (0 << NFCT_TXD_AMOUNT_TXDATABYTES_Pos) | (4 << NFCT_TXD_AMOUNT_TXDATABITS_Pos);
        NRF_NFCT -> TASKS_STARTTX = 1;
}

// prepares the NFCT receiver (EasyDMA) to listen/capture the next command from the NFC reader
void arm_rx() {
        NRF_NFCT -> PACKETPTR = (uint32_t)rx_buf;
        NRF_NFCT -> MAXLEN = sizeof(rx_buf);
        NRF_NFCT -> TASKS_ENABLERXDATA = 1;
}


void setup() {
        Serial.begin(115200);
        while (!Serial && millis() < 2000);

        NRF_NFCT -> TASKS_DISABLE = 1;

        NRF_NFCT -> NFCID1_2ND_LAST = (UID[0] << 16) | (UID[1] << 8) | UID[2];
        NRF_NFCT -> NFCID1_LAST     = (UID[3] << 24) | (UID[4] << 16) | (UID[5] << 8) | UID[6];

        NRF_NFCT -> AUTOCOLRESCONFIG = 0;

        NRF_NFCT -> SENSRES = ATQA;
        NRF_NFCT -> SELRES  = SAK;

        NRF_NFCT -> INTENSET = NFCT_INTENSET_FIELDDETECTED_Msk |
                               NFCT_INTENSET_FIELDLOST_Msk |
                               NFCT_INTENSET_SELECTED_Msk |
                               NFCT_INTENSET_RXFRAMEEND_Msk |
                               NFCT_INTENSET_TXFRAMEEND_Msk;

        NVIC_ClearPendingIRQ(NFCT_IRQn);
        NVIC_SetPriority(NFCT_IRQn, 3);
        NVIC_EnableIRQ(NFCT_IRQn);

        NRF_NFCT -> TASKS_SENSE = 1;
        Serial.println("MIFARE Ultralight EV1 (MF0UL21) Ready.");
}


void loop() {
        if (has_unknown_cmd) {
                has_unknown_cmd = false;
                Serial.printf("Unhandled reader command: 0x%02X\n", last_unknown_cmd);
        }
}


extern "C" void NFCT_IRQHandler(void) {
        if (NRF_NFCT -> EVENTS_FIELDDETECTED) {
                NRF_NFCT -> EVENTS_FIELDDETECTED = 0;                
                NRF_NFCT -> TASKS_ACTIVATE = 1;
        }

        if (NRF_NFCT -> EVENTS_FIELDLOST) {
                NRF_NFCT -> EVENTS_FIELDLOST = 0;                
                is_authenticated = false; // reset auth when RF field is lost
                NRF_NFCT -> TASKS_SENSE = 1;
        }

        if (NRF_NFCT -> EVENTS_SELECTED) {
                NRF_NFCT -> EVENTS_SELECTED = 0;
                is_authenticated = false; // reset auth on new card selection
                arm_rx();
        }

        if (NRF_NFCT -> EVENTS_RXFRAMEEND) {
                NRF_NFCT -> EVENTS_RXFRAMEEND = 0;
                uint8_t command_code = rx_buf[0];

                switch (command_code) {
                        // tested ok
                        case GET_VERSION: {
                                send_bytes(MIFARE_ULTRALIGHT_EV1_128_BYTES_VERSION, 8);
                                break;
                        }
                        // tested ok            
                        case PWD_AUTH: {
                                uint8_t authlim = tag_memory[38][0] & 0x07;
                                if (authlim > 0 && failed_auth_count >= authlim) {
                                        send_NACK(0x00); // Locked out due to too many failed attempts
                                        break;
                                }                     
                                if (memcmp(&rx_buf[1], password, 4) == 0) {
                                        is_authenticated = true;
                                        failed_auth_count = 0;                
                                        send_bytes(pack, 2);
                                } else {
                                        is_authenticated = false;
                                        if (failed_auth_count < 255) failed_auth_count++;
                                        send_NACK(0x00);
                                }
                                break;
                        }
                        // all pages are readable;
                        // the rollover mechanism is implemented when the address is near the end of the accessible memory area
                        // tested ok
                        case READ: {
                                uint8_t start_page = rx_buf[1];
                                if (start_page >= TOTAL_PAGES) {
                                        send_NACK(0x00);
                                        break;
                                }
                                uint8_t out[16] = { 0 };
                                for (uint8_t i = 0; i < 4; i++) {
                                        uint8_t p = (start_page + i) % TOTAL_PAGES;
                                        if (p < (TOTAL_PAGES - 2)) memcpy(&out[i * 4], tag_memory[p], 4);
                                }
                                send_bytes(out, 16);
                                break;
                        }
                        // tested ok
                        case FAST_READ: {
                                uint8_t start_page = rx_buf[1];
                                uint8_t end_page   = rx_buf[2];
                                if (!is_valid_page_range(start_page, end_page)) {
                                        send_NACK(0x00);
                                        break;
                                }
                                uint16_t page_count = (end_page - start_page + 1);
                                uint8_t out[164] = { 0 };
                                for (uint16_t i = 0; i < page_count; i++) {
                                        uint8_t page = start_page + i;
                                        if (page < (TOTAL_PAGES - 2)) memcpy(&out[i * 4], tag_memory[page], 4);                                        
                                }
                                send_bytes(out, page_count * 4);
                                break;
                        }
                        // tested ok
                        case WRITE: {
                                uint8_t page = rx_buf[1];
                                if (is_authenticated && is_writeable_page(page)) {
                                        memcpy(tag_memory[page], &rx_buf[2], 4);
                                        send_ACK();
                                } else send_NACK(0x00);
                                break;
                        }
                        // tested ok
                        case READ_CNT: {
                                uint8_t cntAddr = rx_buf[1];
                                bool invalid_counter_address = cntAddr > 0x02;
                                if (invalid_counter_address) {
                                        send_NACK(0x00);
                                        break;
                                }
                                uint32_t val = counters[cntAddr] & 0x00FFFFFF;
                                uint8_t cnt_resp[3] = {
                                        (uint8_t)(val & 0xFF),         // Byte 0: LSB
                                        (uint8_t)((val >> 8) & 0xFF),  // Byte 1: Middle byte
                                        (uint8_t)((val >> 16) & 0xFF)  // Byte 2: MSB
                                };
                                send_bytes(cnt_resp, 3);
                                break;
                        }
                        // tested ok
                        case INCR_CNT: {
                                uint8_t cntAddr = rx_buf[1];
                                bool invalid_counter_address = cntAddr > 0x02;
                                if (invalid_counter_address) {
                                        send_NACK(0x00);
                                        break;
                                }
                                uint32_t increment = (uint32_t)rx_buf[2] |
                                                ((uint32_t)rx_buf[3] << 8) |
                                                ((uint32_t)rx_buf[4] << 16);
                                uint32_t current = counters[cntAddr] & 0x00FFFFFF;

                                // Monotonic check: reject if increment would overflow 24-bit max (0xFFFFFF)
                                if ((current + increment) > 0x00FFFFFF) {
                                        send_NACK(0x00);
                                } else {
                                        counters[cntAddr] = current + increment;
                                        send_ACK();
                                }
                                break;
                        }
                        // tested ok
                        case READ_SIG: {
                                send_bytes(signature, 32);
                                break;
                        }                                
                        default: {
                                last_unknown_cmd = command_code;
                                has_unknown_cmd = true;
                                send_NACK(0x00);
                                break;
                        }                                
                }
                
        }

        if (NRF_NFCT -> EVENTS_TXFRAMEEND) {
                NRF_NFCT -> EVENTS_TXFRAMEEND = 0;
                arm_rx();
        }
}       



