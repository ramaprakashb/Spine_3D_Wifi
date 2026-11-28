#include <stdint.h>
#include <stddef.h>

/* --- RA6E2 Memory-Mapped Registers --- */
#define R_SYSTEM_SCKDIVCR   (*(volatile uint32_t *)0x4001E020u)
#define R_SYSTEM_SCKSCR     (*(volatile uint8_t  *)0x4001E026u)
#define R_SYSTEM_HOCOCR     (*(volatile uint8_t  *)0x4001E036u)
#define R_SYSTEM_OSCSF      (*(volatile uint8_t  *)0x4001E03Cu)
#define R_SYSTEM_PRCR       (*(volatile uint16_t *)0x4001E3FEu)

#define R_MSTP_MSTPCRB      (*(volatile uint32_t *)0x40084004u)
#define MSTPB_SCI0          (1u << 31)
#define MSTPB_SCI9          (1u << 22)

#define R_PMISC_PWPR        (*(volatile uint8_t  *)0x40080D03u)
#define R_PFS_PIN(port,pin) (*(volatile uint32_t *)(0x40080800u + (((port) * 16u + (pin)) * 4u)))

/* Port registers: PCNTR1 (+0x00), PCNTR2 (+0x04), PCNTR3 (+0x08) */
#define R_PORT_PCNTR1(p)    (*(volatile uint32_t *)(0x40080000u + ((p) * 0x20u) + 0x00u))
#define R_PORT_PCNTR2(p)    (*(volatile uint32_t *)(0x40080000u + ((p) * 0x20u) + 0x04u))
#define R_PORT_PCNTR3(p)    (*(volatile uint32_t *)(0x40080000u + ((p) * 0x20u) + 0x08u))

/* SCI registers */
typedef struct {
    volatile uint8_t SMR;
    volatile uint8_t BRR;
    volatile uint8_t SCR;
    volatile uint8_t TDR;
    volatile uint8_t SSR;
    volatile uint8_t RDR;
    volatile uint8_t SCMR;
    volatile uint8_t SEMR;
    volatile uint8_t SNFR;
    volatile uint8_t SIMR1;
    volatile uint8_t SIMR2;
    volatile uint8_t SIMR3;
    volatile uint8_t SISR;
    volatile uint8_t SPMR;
    volatile uint16_t TDRHL;
    volatile uint16_t RDRHL;
    volatile uint8_t MDDR;
} SCI_Type;

#define R_SCI0  ((SCI_Type *)0x40118000u)
#define R_SCI9  ((SCI_Type *)0x40118900u)

#define SSR_ORER (1u << 5)
#define SSR_FER  (1u << 4)
#define SSR_PER  (1u << 3)
#define SSR_RDRF (1u << 6)
#define SSR_TDRE (1u << 7)
#define SCR_TE   (1u << 5)
#define SCR_RE   (1u << 4)

/* SysTick for delays at 20 MHz HOCO */
#define SYST_CSR (*(volatile uint32_t *)0xE000E010u)
#define SYST_RVR (*(volatile uint32_t *)0xE000E014u)
#define SYST_CVR (*(volatile uint32_t *)0xE000E018u)

/* --- Pin Assignments (BGK-RA6E2) ---
 * Vibrator Actuator : P104 (+ LED1 P207, LED2 P206)
 * Shared I2C Bus    : SCL = P100 (D15), SDA = P101 (D14)
 * 3x MPU-6050 AD0   : MPU1 = P105 (D2), MPU2 = P408 (D3), MPU3 = P500 (D4)
 */
#define VIB_PORT   1u
#define VIB_PIN    4u
#define SCL_PORT   1u
#define SCL_PIN    0u
#define SDA_PORT   1u
#define SDA_PIN    1u

static const uint8_t mpu_ad0_port[3] = { 1u, 4u, 5u };
static const uint8_t mpu_ad0_pin[3]  = { 5u, 8u, 0u };

/* --- Shared Debug / Telemetry Structure at 0x20000000 --- */
typedef struct {
    uint32_t magic;         /* 0x57494649 = "WIFI" */
    uint32_t state;         /* 0=init, 1=probing, 2=connecting, 3=connected, 4=error */
    uint32_t active_pmod;   /* 0=none, 1=PMOD1(SCI9), 2=PMOD2(SCI0) */
    uint32_t log_len;
    char     ip_addr[32];
    int32_t  pitch_x10[3];  /* Pitch in 0.1 deg for MPU1, MPU2, MPU3 */
    int32_t  roll_x10[3];   /* Roll in 0.1 deg */
    uint8_t  mpu_ok[3];     /* 1 if MPU responded on I2C, 0 otherwise */
    uint8_t  vibrator_on;   /* 1 if vibrator currently active */
    int32_t  slouch_deg;    /* Computed slouch angle */
    int32_t  threshold_deg; /* Slouch alert threshold (default 15 deg) */
    uint32_t tcp_port;      /* Active TCP server port */
    char     log[1024];
} wifi_status_t;

volatile wifi_status_t g_wifi_status __attribute__((section(".data"))) = {
    .magic = 0x57494649u,
    .state = 0u,
    .active_pmod = 0u,
    .log_len = 0u,
    .ip_addr = {0},
    .pitch_x10 = {0, 0, 0},
    .roll_x10 = {0, 0, 0},
    .mpu_ok = {0, 0, 0},
    .vibrator_on = 0u,
    .slouch_deg = 0,
    .threshold_deg = 15,
    .tcp_port = 5000u,
    .log = {0}
};

static int32_t baseline_pitch_x10[3] = {0, 0, 0};

static void log_char(char c) {
    if (g_wifi_status.log_len < sizeof(g_wifi_status.log) - 1u) {
        g_wifi_status.log[g_wifi_status.log_len++] = c;
        g_wifi_status.log[g_wifi_status.log_len] = '\0';
    }
}

static void log_str(const char *s) {
    while (*s) {
        log_char(*s++);
    }
}

static void delay_us(uint32_t us) {
    for (volatile uint32_t i = 0; i < us * 4u; i++) {
        __asm volatile ("nop");
    }
}

static void delay_ms(uint32_t ms) {
    SYST_RVR = 20000u - 1u; /* 1 ms at 20 MHz HOCO */
    SYST_CVR = 0u;
    SYST_CSR = 0x05u;
    for (uint32_t i = 0; i < ms; i++) {
        while ((SYST_CSR & (1u << 16)) == 0u) {}
    }
    SYST_CSR = 0u;
}

static void clock_init_hoco_20mhz(void) {
    R_SYSTEM_PRCR = 0xA503u;
    R_SYSTEM_HOCOCR = 0x00u;
    while ((R_SYSTEM_OSCSF & 0x01u) == 0u) {}
    R_SYSTEM_SCKDIVCR = 0x00000000u;
    R_SYSTEM_SCKSCR = 0x00u;
    R_SYSTEM_PRCR = 0xA500u;
}

static void pfs_unlock(void) {
    R_PMISC_PWPR = 0x00u;
    R_PMISC_PWPR = 0x40u;
}

static void pfs_lock(void) {
    R_PMISC_PWPR = 0x00u;
    R_PMISC_PWPR = 0x80u;
}

static void gpio_set_output(uint32_t port, uint32_t pin, int level) {
    if (level) {
        R_PORT_PCNTR3(port) = (1u << pin);
    } else {
        R_PORT_PCNTR3(port) = (1u << (pin + 16u));
    }
    R_PORT_PCNTR1(port) |= (1u << pin);
}

static void gpio_set_input(uint32_t port, uint32_t pin) {
    R_PORT_PCNTR1(port) &= ~(1u << pin);
}

static int gpio_read(uint32_t port, uint32_t pin) {
    return (R_PORT_PCNTR2(port) & (1u << pin)) ? 1 : 0;
}

static void vibrator_set(int on) {
    g_wifi_status.vibrator_on = (uint8_t)(on ? 1u : 0u);
    gpio_set_output(VIB_PORT, VIB_PIN, on);
    gpio_set_output(2u, 6u, on); /* Mirror on LED2 */
}

static void vibrator_pulse(int count, uint32_t on_ms, uint32_t off_ms) {
    for (int i = 0; i < count; i++) {
        vibrator_set(1);
        delay_ms(on_ms);
        vibrator_set(0);
        delay_ms(off_ms);
    }
}

static void leds_and_io_init(void) {
    pfs_unlock();
    R_PFS_PIN(VIB_PORT, VIB_PIN) = 0x00000000u;
    R_PFS_PIN(SCL_PORT, SCL_PIN) = 0x00000000u;
    R_PFS_PIN(SDA_PORT, SDA_PIN) = 0x00000000u;
    for (int i = 0; i < 3; i++) {
        R_PFS_PIN(mpu_ad0_port[i], mpu_ad0_pin[i]) = 0x00000000u;
    }
    pfs_lock();

    vibrator_set(0);
    gpio_set_output(2u, 7u, 0); /* LED1 */
    gpio_set_output(2u, 6u, 0); /* LED2 */

    /* Release I2C lines (open-drain style via input with external/internal pullup) */
    gpio_set_input(SCL_PORT, SCL_PIN);
    gpio_set_input(SDA_PORT, SDA_PIN);

    /* Deselect all 3 MPU-6050s (AD0 = HIGH -> address 0x69) */
    for (int i = 0; i < 3; i++) {
        gpio_set_output(mpu_ad0_port[i], mpu_ad0_pin[i], 1);
    }
}

static void led1_set(int on) { gpio_set_output(2u, 7u, on); }

/* --- Software Bit-Banged I2C for 3x MPU-6050 --- */
static void scl_high(void) { gpio_set_input(SCL_PORT, SCL_PIN); delay_us(5u); }
static void scl_low(void)  { gpio_set_output(SCL_PORT, SCL_PIN, 0); delay_us(5u); }
static void sda_high(void) { gpio_set_input(SDA_PORT, SDA_PIN); delay_us(5u); }
static void sda_low(void)  { gpio_set_output(SDA_PORT, SDA_PIN, 0); delay_us(5u); }

static void i2c_start(void) {
    sda_high(); scl_high();
    sda_low();  scl_low();
}

static void i2c_stop(void) {
    sda_low(); scl_high(); sda_high();
}

static int i2c_write_byte(uint8_t data) {
    for (int i = 7; i >= 0; i--) {
        if ((data >> i) & 1u) sda_high(); else sda_low();
        scl_high();
        scl_low();
    }
    sda_high();
    scl_high();
    int ack = (gpio_read(SDA_PORT, SDA_PIN) == 0) ? 1 : 0;
    scl_low();
    return ack;
}

static uint8_t i2c_read_byte(int ack) {
    uint8_t val = 0u;
    sda_high();
    for (int i = 7; i >= 0; i--) {
        scl_high();
        if (gpio_read(SDA_PORT, SDA_PIN)) val |= (uint8_t)(1u << i);
        scl_low();
    }
    if (ack) sda_low(); else sda_high();
    scl_high();
    scl_low();
    sda_high();
    return val;
}

static int mpu_write_reg(uint8_t reg, uint8_t val) {
    i2c_start();
    if (!i2c_write_byte(0x68u << 1)) { i2c_stop(); return 0; }
    if (!i2c_write_byte(reg))        { i2c_stop(); return 0; }
    if (!i2c_write_byte(val))        { i2c_stop(); return 0; }
    i2c_stop();
    return 1;
}

static int mpu_read_bytes(uint8_t reg, uint8_t *buf, int len) {
    i2c_start();
    if (!i2c_write_byte(0x68u << 1))       { i2c_stop(); return 0; }
    if (!i2c_write_byte(reg))              { i2c_stop(); return 0; }
    i2c_start();
    if (!i2c_write_byte((0x68u << 1) | 1u)){ i2c_stop(); return 0; }
    for (int i = 0; i < len; i++) {
        buf[i] = i2c_read_byte(i < (len - 1));
    }
    i2c_stop();
    return 1;
}

/* Fast integer approximation of atan2(y, x) in 0.1 degrees */
static int32_t fast_atan2_deg10(int32_t y, int32_t x) {
    if (x == 0 && y == 0) return 0;
    int32_t ax = (x < 0) ? -x : x;
    int32_t ay = (y < 0) ? -y : y;
    int32_t num, den, angle;
    if (ax >= ay) {
        num = ay * 450;
        den = ax;
        angle = (den != 0) ? (num / den) : 0;
    } else {
        num = ax * 450;
        den = ay;
        angle = 900 - ((den != 0) ? (num / den) : 0);
    }
    if (x < 0) angle = 1800 - angle;
    if (y < 0) angle = -angle;
    return angle;
}

static void mpu_select(int idx) {
    for (int i = 0; i < 3; i++) {
        gpio_set_output(mpu_ad0_port[i], mpu_ad0_pin[i], (i == idx) ? 0 : 1);
    }
    delay_us(20u);
}

static void mpus_init(void) {
    for (int i = 0; i < 3; i++) {
        mpu_select(i);
        uint8_t who = 0u;
        if (mpu_read_bytes(0x75u, &who, 1) && (who == 0x68u || who == 0x70u || who == 0x71u)) {
            mpu_write_reg(0x6Bu, 0x00u); /* Wake up MPU-6050 */
            g_wifi_status.mpu_ok[i] = 1u;
        } else {
            g_wifi_status.mpu_ok[i] = 0u;
        }
    }
}

static void mpus_sample(void) {
    int32_t max_dev = 0;
    for (int i = 0; i < 3; i++) {
        if (!g_wifi_status.mpu_ok[i]) continue;
        mpu_select(i);
        uint8_t raw[6];
        if (mpu_read_bytes(0x3Bu, raw, 6)) {
            int16_t ax = (int16_t)((raw[0] << 8) | raw[1]);
            int16_t ay = (int16_t)((raw[2] << 8) | raw[3]);
            int16_t az = (int16_t)((raw[4] << 8) | raw[5]);
            int32_t pitch = fast_atan2_deg10(ax, az);
            int32_t roll  = fast_atan2_deg10(ay, az);
            g_wifi_status.pitch_x10[i] = pitch;
            g_wifi_status.roll_x10[i]  = roll;
            int32_t dev = (pitch - baseline_pitch_x10[i]) / 10;
            if (dev < 0) dev = -dev;
            if (dev > max_dev) max_dev = dev;
        }
    }
    g_wifi_status.slouch_deg = max_dev;
}

/* --- SCI UART Driver --- */
static void sci_init_115200(SCI_Type *sci) {
    sci->SCR = 0x00u;
    sci->SIMR1 = 0x00u;
    sci->SCMR = 0xF2u;
    sci->SMR = 0x00u;
    sci->SEMR = (1u << 6) | (1u << 4) | (1u << 2);
    sci->BRR = 20u;
    sci->MDDR = 248u;
    delay_ms(2u);
    sci->SSR &= (uint8_t)~(SSR_ORER | SSR_FER | SSR_PER);
    sci->SCR = (SCR_TE | SCR_RE);
}

static void pmod1_uart_init(void) {
    R_MSTP_MSTPCRB &= ~MSTPB_SCI9;
    pfs_unlock();
    R_PFS_PIN(1u, 9u)  = (0x05u << 24) | (1u << 16);
    R_PFS_PIN(1u, 10u) = (0x05u << 24) | (1u << 16);
    R_PFS_PIN(0u, 5u)  = 0x00000000u;
    pfs_lock();
    sci_init_115200(R_SCI9);
}

static void pmod2_uart_init(void) {
    R_MSTP_MSTPCRB &= ~MSTPB_SCI0;
    pfs_unlock();
    R_PFS_PIN(4u, 11u) = (0x04u << 24) | (1u << 16);
    R_PFS_PIN(4u, 10u) = (0x04u << 24) | (1u << 16);
    R_PFS_PIN(4u, 7u)  = 0x00000000u;
    pfs_lock();
    sci_init_115200(R_SCI0);
}

static void sci_putc(SCI_Type *sci, char c) {
    while ((sci->SSR & SSR_TDRE) == 0u) {}
    sci->TDR = (uint8_t)c;
}

static void sci_puts(SCI_Type *sci, const char *s) {
    while (*s) {
        sci_putc(sci, *s++);
    }
}

static int sci_getc_timeout(SCI_Type *sci, char *out, uint32_t timeout_ms) {
    SYST_RVR = 20000u - 1u;
    SYST_CVR = 0u;
    SYST_CSR = 0x05u;
    uint32_t elapsed = 0u;
    while (elapsed < timeout_ms) {
        if (sci->SSR & (SSR_ORER | SSR_FER | SSR_PER)) {
            sci->SSR &= (uint8_t)~(SSR_ORER | SSR_FER | SSR_PER);
        }
        if (sci->SSR & SSR_RDRF) {
            *out = (char)sci->RDR;
            SYST_CSR = 0u;
            return 1;
        }
        if (SYST_CSR & (1u << 16)) {
            elapsed++;
        }
    }
    SYST_CSR = 0u;
    return 0;
}

static void sci_flush_rx(SCI_Type *sci) {
    char dummy;
    while (sci_getc_timeout(sci, &dummy, 5u)) {}
}

static int str_contains(const char *haystack, const char *needle) {
    if (!*needle) return 1;
    for (size_t i = 0; haystack[i]; i++) {
        size_t j = 0;
        while (needle[j] && haystack[i + j] == needle[j]) {
            j++;
        }
        if (!needle[j]) return 1;
    }
    return 0;
}

static int send_at_wait(SCI_Type *sci, const char *cmd, const char *expect, uint32_t timeout_ms, char *resp_buf, size_t resp_cap) {
    sci_flush_rx(sci);
    log_str("> ");
    log_str(cmd);
    log_char('\n');

    sci_puts(sci, cmd);
    sci_puts(sci, "\r\n");

    size_t idx = 0u;
    resp_buf[0] = '\0';

    SYST_RVR = 20000u - 1u;
    SYST_CVR = 0u;
    SYST_CSR = 0x05u;
    uint32_t elapsed = 0u;

    while (elapsed < timeout_ms) {
        if (sci->SSR & (SSR_ORER | SSR_FER | SSR_PER)) {
            sci->SSR &= (uint8_t)~(SSR_ORER | SSR_FER | SSR_PER);
        }
        if (sci->SSR & SSR_RDRF) {
            char c = (char)sci->RDR;
            if (idx < resp_cap - 1u) {
                resp_buf[idx++] = c;
                resp_buf[idx] = '\0';
            }
            log_char(c);
            if (c == '\n') {
                if (str_contains(resp_buf, expect)) {
                    SYST_CSR = 0u;
                    return 1;
                }
                if (str_contains(resp_buf, "ERROR") || str_contains(resp_buf, "FJAP:0")) {
                    SYST_CSR = 0u;
                    return 0;
                }
            }
        }
        if (SYST_CSR & (1u << 16)) {
            elapsed++;
        }
    }
    SYST_CSR = 0u;
    return 0;
}

static void extract_ip(const char *buf, char *ip_out, size_t cap) {
    const char *p = buf;
    while (*p) {
        if (p[0] == 'J' && p[1] == 'A' && p[2] == 'P' && p[3] == ':') {
            int commas = 0;
            while (*p && *p != '\r' && *p != '\n') {
                if (*p == ',') {
                    commas++;
                    if (commas == 2) {
                        p++;
                        size_t i = 0;
                        while (*p && *p != '\r' && *p != '\n' && *p != ',' && i < cap - 1u) {
                            ip_out[i++] = *p++;
                        }
                        ip_out[i] = '\0';
                        return;
                    }
                }
                p++;
            }
        }
        p++;
    }
}

static int probe_pmod(SCI_Type *sci, uint32_t reset_port, uint32_t reset_pin, uint32_t pmod_id) {
    char buf[256];
    gpio_set_output(reset_port, reset_pin, 0);
    delay_ms(50u);
    gpio_set_output(reset_port, reset_pin, 1);
    delay_ms(2500u);

    for (int attempt = 0; attempt < 4; attempt++) {
        if (send_at_wait(sci, "AT", "OK", 600u, buf, sizeof(buf))) {
            g_wifi_status.active_pmod = pmod_id;
            return 1;
        }
        delay_ms(300u);
    }
    return 0;
}

static void handle_tcp_line(const char *line) {
    if (str_contains(line, "VIB:ON")) {
        vibrator_set(1);
    } else if (str_contains(line, "VIB:OFF")) {
        vibrator_set(0);
    } else if (str_contains(line, "CAL")) {
        mpus_sample();
        for (int i = 0; i < 3; i++) {
            baseline_pitch_x10[i] = g_wifi_status.pitch_x10[i];
        }
        vibrator_pulse(2, 80u, 80u);
    } else if (str_contains(line, "+TRDTS:") || str_contains(line, "VIB:PULSE") || str_contains(line, "BLINK")) {
        vibrator_pulse(3, 200u, 150u);
    }
}

int main(void) {
    clock_init_hoco_20mhz();
    leds_and_io_init();
    mpus_init();

    g_wifi_status.state = 1u;
    led1_set(1);

    pmod2_uart_init();
    pmod1_uart_init();

    SCI_Type *wifi_sci = NULL;

    log_str("[PROBE PMOD2]\n");
    if (probe_pmod(R_SCI0, 4u, 7u, 2u)) {
        wifi_sci = R_SCI0;
    } else {
        log_str("[PROBE PMOD1]\n");
        if (probe_pmod(R_SCI9, 0u, 5u, 1u)) {
            wifi_sci = R_SCI9;
        }
    }

    if (!wifi_sci) {
        g_wifi_status.state = 4u;
        log_str("[ERR] No DA16600 response\n");
        led1_set(0);
        vibrator_set(1);
        while (1) { delay_ms(500u); }
    }

    g_wifi_status.state = 2u;
    char resp[512];

    int ok = 0;
    for (int retry = 0; retry < 3 && !ok; retry++) {
        ok = send_at_wait(wifi_sci, "AT+WFJAPA='SAUL GOODMAN','88888888'", "JAP:1", 25000u, resp, sizeof(resp));
        if (!ok) {
            delay_ms(2000u);
        }
    }

    if (ok) {
        extract_ip(resp, (char *)g_wifi_status.ip_addr, sizeof(g_wifi_status.ip_addr));
        g_wifi_status.state = 3u;
        led1_set(1);

        /* Start TCP server on first free port 5000..5005 */
        delay_ms(1000u);
        const char *port_cmds[6] = {
            "AT+TRTS=5000", "AT+TRTS=5001", "AT+TRTS=5002",
            "AT+TRTS=5003", "AT+TRTS=5004", "AT+TRTS=5005"
        };
        for (int s = 0; s < 6; s++) {
            if (send_at_wait(wifi_sci, port_cmds[s], "OK", 2000u, resp, sizeof(resp))) {
                g_wifi_status.tcp_port = 5000u + (uint32_t)s;
                break;
            }
            delay_ms(300u);
        }

        char line[256];
        size_t lidx = 0u;
        uint32_t sample_tick = 0u;

        while (1) {
            if (wifi_sci->SSR & (SSR_ORER | SSR_FER | SSR_PER)) {
                wifi_sci->SSR &= (uint8_t)~(SSR_ORER | SSR_FER | SSR_PER);
            }
            if (wifi_sci->SSR & SSR_RDRF) {
                char c = (char)wifi_sci->RDR;
                log_char(c);
                if (c == '\n' || c == '\r') {
                    line[lidx] = '\0';
                    if (lidx > 0u) {
                        handle_tcp_line(line);
                    }
                    lidx = 0u;
                } else if (lidx < sizeof(line) - 1u) {
                    line[lidx++] = c;
                }
            }

            /* Periodically sample 3x MPU-6050 and auto-actuate vibrator if slouching */
            if (++sample_tick >= 200000u) {
                sample_tick = 0u;
                mpus_sample();
                if ((g_wifi_status.mpu_ok[0] || g_wifi_status.mpu_ok[1] || g_wifi_status.mpu_ok[2]) &&
                    g_wifi_status.slouch_deg > g_wifi_status.threshold_deg) {
                    vibrator_pulse(1, 150u, 50u);
                }
            }
        }
    } else {
        g_wifi_status.state = 4u;
        led1_set(0);
    }

    while (1) {
        delay_ms(1000u);
    }
    return 0;
}
