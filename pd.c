#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "portable.h"
#include "timers.h"

#include "pd.h"

// stusb4531 in hybrid mode. the chip negotiates on its own from its nvm (the
// factory settings ask for 30 W), which boots the board. then we post our own
// request for 20 V at the current the coils need.
// st documents: DS15023 (datasheet), RM0562 (registers), AN6469 (sending a
// request), AN6466 (reading the contract back).

#define COIL_MV            20000  // only ever 20 V, the vbus fets don't allow more
#define WANT_MA             5000
#define MIN_MA              4000  // one coil pulls up to 3.6 A. less than this: coils stay off
#define ARM_MIN_VOLTS      18.0f  // measured supply to arm
#define ARM_MAX_VOLTS      22.0f
#define RUN_MIN_VOLTS      16.0f  // while armed, allows for sag under a coil. above a 15 V contract
#define RUN_MAX_VOLTS      23.0f

#define BOOT_MS             4000  // pdInit gives up waiting (pdDrive keeps trying)
#define POLL_MS               10
#define CONTRACT_MS          100  // contract readback while armed
#define ACCEPT_MS             20  // request sent -> accepted, AN6469
#define TRANSITION_MS       1000  // accepted -> supply ready
#define SETTLE_MS           1000  // supply ready -> measured good
#define RETRY_MS            1000
#define GOOD_POLLS             5  // consecutive, to arm
#define BAD_POLLS              3  // consecutive, to disarm

// registers (RM0562), multi byte ones are little endian
#define REG_VID             0x00
#define REG_ALERT_MASK      0x11
#define   ALERT_PD            (1<<2)
#define REG_PD_EVENT        0x12  // clear on read
#define REG_PD_EVENT_MASK   0x13
#define   EVENT_TX_READY      (1<<7)
#define   EVENT_TRANS_END     (1<<1)
#define   EVENT_TRANS_WINDOW  (1<<0)
#define REG_PD_STATUS       0x1B
#define   DATA_ROLE_DFP       (1<<0)
#define REG_NVM_STATUS      0x1F
#define   NVM_LOADED          (1<<7)
#define REG_PE_FSM          0x21
#define   PE_SNK_READY        0x10
#define REG_COMMAND         0x31
#define   CMD_TX_SEND_MSG     0x01
#define REG_APPLI_CTRL      0x3E
#define   MISMATCH_PD         (1<<3)
#define REG_GPIO_CTRL       0x40
#define   POWER_OK4           0x03  // our contract counts as the variable pdo: gpod low
#define REG_DEVICE_PDP      0x51  // 0.5 W steps
#define REG_NUM_PDO         0x52
#define REG_ALGO            0x56
#define REG_APDO_MAX_V      0x57  // 100 mV steps
#define REG_APDO_MIN_V      0x58
#define REG_APDO_MAX_I      0x59  // 50 mA steps
#define REG_RX_HEADER       0x62
#define REG_TX_BYTE_CNT     0x81
#define REG_TX_HEADER       0x82
#define REG_TX_DATA         0x84
#define REG_SRC_PDO1        0xA0
#define REG_RDO             0xBC
#define REG_PDO_NEGOTIATED  0xC4

typedef enum {
    PD_FIND,         // look for the chip
    PD_WAIT_READY,   // a contract, any contract
    PD_ACCEPT,       // request sent
    PD_TRANSITION,   // accepted, supply changing
    PD_SETTLE,       // contract good, check the real voltage
    PD_ARMED,
    PD_RETRY,        // something failed, wait a bit
    PD_STOPPED
} pdState_t;

static pdState_t state = PD_STOPPED;
static uint32_t stateAt;      // when the state was entered
static uint32_t polledAt;
static uint32_t contractAt;
static int handles[2] = { -1, -1 };
static int handle = -1;
static uint8_t events;        // collected while a request is out
static int good, bad, badReads;
static const char *lastFailure;

//////////////////////////////////////////////////////////////////////////

static bool readRegs(uint8_t reg, uint8_t *buf, unsigned len) {
    return i2cReadI2CBlockData( handle, reg, (char*)buf, len ) == (int)len;
}

static bool writeRegs(uint8_t reg, const uint8_t *buf, unsigned len) {
    return i2cWriteI2CBlockData( handle, reg, (char*)buf, len ) == 0;
}

static bool write8(uint8_t reg, uint8_t v) {
    return writeRegs( reg, &v, 1 );
}

static bool update8(uint8_t reg, uint8_t clear, uint8_t set) {
    uint8_t v;
    return readRegs( reg, &v, 1 ) && write8( reg, (v & ~clear) | set );
}

static bool read32(uint8_t reg, uint32_t *v) {
    uint8_t b[4];
    if ( !readRegs( reg, b, sizeof(b) ) ) return false;
    *v = b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
    return true;
}

static void enter(pdState_t s) {
    state = s;
    stateAt = getSysTime();
    good = bad = badReads = 0;
}

static void disarm(void) {
    gpioWrite( COIL_ENABLE, 0 );
}

static void fail(const char *why) {
    disarm();
    if ( why != lastFailure ) { // retries forever, say it once
        printf("pd: %s, coils off\n", why);
        lastFailure = why;
    }
    enter( PD_RETRY );
}

//////////////////////////////////////////////////////////////////////////

// what the source granted. false on an i2c error
static bool readContract(int *mv, int *ma) {
    uint32_t pdo, rdo;
    *mv = *ma = 0;
    if ( !read32( REG_RDO, &rdo ) || !read32( REG_PDO_NEGOTIATED, &pdo ) ) {
        return false;
    }
    if ( ( pdo >> 30 ) == 0 ) {            // fixed
        *mv = ( ( pdo >> 10 ) & 0x3ff ) * 50;
        *ma = ( ( rdo >> 10 ) & 0x3ff ) * 10;
    } else if ( ( pdo >> 28 ) == 0x0e ) {  // spr avs, the chip's own algorithm may pick it
        *mv = ( ( rdo >> 9 ) & 0xfff ) * 25;
        *ma = ( rdo & 0x7f ) * 50;
    }
    return true;                           // anything else isn't ours: 0 V
}

static bool contractGood(int mv, int ma) {
    return mv == COIL_MV && ma >= MIN_MA;
}

// one time setup, all volatile registers (the nvm isn't touched)
static bool configure(void) {
    uint8_t id[4];
    if ( !readRegs( REG_VID, id, sizeof(id) ) ) return false;
    printf("pd: stusb4531 vid %02x%02x pid %02x%02x\n", id[1], id[0], id[3], id[2]);

    // if the source sends new capabilities the chip answers by itself. have it
    // ask for the same 20 V as we do: fixed pdos plus a "variable" one that is
    // 20 V only, and take what current there is.
    return write8( REG_DEVICE_PDP, COIL_MV / 1000 * WANT_MA / 1000 * 2 )
        && write8( REG_APDO_MAX_V, COIL_MV / 100 )
        && write8( REG_APDO_MIN_V, COIL_MV / 100 )
        && write8( REG_APDO_MAX_I, WANT_MA / 50 )
        && update8( REG_ALGO, 0xC0, 0x40 )
        && update8( REG_APPLI_CTRL, 0, MISMATCH_PD )
        // events have to be unmasked, we poll them instead of using PD_ALERT
        && update8( REG_PD_EVENT_MASK, EVENT_TX_READY | EVENT_TRANS_END | EVENT_TRANS_WINDOW, 0 )
        && update8( REG_ALERT_MASK, ALERT_PD, 0 );
}

// look through the source's offers and ask for 20 V
static void request(void) {
    uint8_t n;
    if ( !readRegs( REG_NUM_PDO, &n, 1 ) ) {
        fail( "i2c error" );
        return;
    }
    n = ( n >> 4 ) & 0x07;

    int position = 0;
    int ma = 0;
    for (int i=0; i<n; i++) {
        uint32_t pdo;
        if ( !read32( REG_SRC_PDO1 + i*4, &pdo ) ) {
            fail( "i2c error" );
            return;
        }
        bool fixed = ( pdo >> 30 ) == 0;
        int mv = ( ( pdo >> 10 ) & 0x3ff ) * 50;
        if ( i == 0 && ( !fixed || mv != 5000 ) ) {
            fail( "bad source capabilities" ); // the first is always fixed 5 V
            return;
        }
        if ( fixed && mv == COIL_MV ) {
            position = i + 1;
            ma = ( pdo & 0x3ff ) * 10;
        }
    }
    if ( !position ) {
        fail( "charger has no 20 V" );
        return;
    }
    if ( ma < MIN_MA ) {
        fail( "charger or cable can't supply 4 A at 20 V" );
        return;
    }
    if ( ma > WANT_MA ) ma = WANT_MA;

    uint8_t rx[2], role, dummy;
    if ( !readRegs( REG_RX_HEADER, rx, sizeof(rx) ) || !readRegs( REG_PD_STATUS, &role, 1 ) ) {
        fail( "i2c error" );
        return;
    }
    // request, 1 data object, sink. the chip fills in the message id
    uint16_t header = 0x02 | 1 << 12 | ( rx[0] & 0xC0 ) | ( ( role & DATA_ROLE_DFP ) ? 1 << 5 : 0 );
    uint32_t rdo = (uint32_t)position << 28
                 | 1u << 25              // usb communication capable (the console)
                 | 1u << 24              // no usb suspend
                 | (uint32_t)( ma / 10 ) << 10
                 | (uint32_t)( ma / 10 );
    const uint8_t h[2] = { header, header >> 8 };
    const uint8_t d[4] = { rdo, rdo >> 8, rdo >> 16, rdo >> 24 };

    printf("pd: requesting 20 V %d mA (pdo %d)\n", ma, position);
    events = 0;
    if ( !update8( REG_GPIO_CTRL, 0x03, POWER_OK4 ) ||
         !write8( REG_TX_BYTE_CNT, sizeof(h) + sizeof(d) ) ||
         !writeRegs( REG_TX_HEADER, h, sizeof(h) ) ||
         !writeRegs( REG_TX_DATA, d, sizeof(d) ) ||
         !readRegs( REG_PD_EVENT, &dummy, 1 ) ||   // drop old events
         !write8( REG_COMMAND, CMD_TX_SEND_MSG ) ) {
        fail( "i2c error" );
        return;
    }
    enter( PD_ACCEPT );
}

static bool collectEvents(void) {
    uint8_t e;
    if ( !readRegs( REG_PD_EVENT, &e, 1 ) ) return false;
    events |= e;
    return true;
}

//////////////////////////////////////////////////////////////////////////

static void watch(uint32_t now) {
    float volts = coilSupplyVolts();
    bad = ( volts < RUN_MIN_VOLTS || volts > RUN_MAX_VOLTS ) ? bad + 1 : 0;
    if ( bad >= BAD_POLLS ) {
        fail( "coil supply out of range" );
        return;
    }
    if ( (uint32_t)( now - contractAt ) < CONTRACT_MS ) {
        return;
    }
    contractAt = now;
    int mv, ma;
    if ( !readContract( &mv, &ma ) ) {
        if ( ++badReads >= BAD_POLLS ) fail( "i2c error" );
        return;
    }
    badReads = 0;
    if ( !contractGood( mv, ma ) ) {
        fail( "lost the 20 V contract" );
    }
}

void pdDrive(void) {
    uint32_t now = getSysTime();
    if ( state == PD_STOPPED || (uint32_t)( now - polledAt ) < POLL_MS ) {
        return;
    }
    polledAt = now;
    uint32_t elapsed = now - stateAt;
    uint8_t v;
    int mv, ma;

    switch ( state ) {
        case PD_FIND:
            // 0x28 or 0x29, from the resistor on ADD0
            for (int i=0; i<2; i++) {
                handle = handles[i];
                if ( readRegs( REG_NVM_STATUS, &v, 1 ) && ( v & NVM_LOADED ) && configure() ) {
                    enter( PD_WAIT_READY );
                    return;
                }
            }
            handle = -1;
            fail( "no stusb4531" );
            break;

        case PD_WAIT_READY:
            if ( !readRegs( REG_PE_FSM, &v, 1 ) ) {
                fail( "i2c error" );
            } else if ( v != PE_SNK_READY ) {
                if ( elapsed > RETRY_MS ) fail( "no usb-c pd charger" );
            } else if ( !readContract( &mv, &ma ) ) {
                fail( "i2c error" );
            } else if ( contractGood( mv, ma ) ) {
                enter( PD_SETTLE ); // already there, e.g. only the mcu was reset
            } else {
                request();
            }
            break;

        case PD_ACCEPT:
            if ( !collectEvents() ) {
                fail( "i2c error" );
            } else if ( events & ( EVENT_TRANS_WINDOW | EVENT_TRANS_END ) ) {
                enter( PD_TRANSITION );
            } else if ( elapsed > ACCEPT_MS ) {
                fail( "20 V request not accepted" );
            }
            break;

        case PD_TRANSITION:
            if ( !( events & EVENT_TRANS_END ) && !collectEvents() ) {
                fail( "i2c error" );
            } else if ( events & EVENT_TRANS_END ) {
                if ( !readContract( &mv, &ma ) ) {
                    fail( "i2c error" );
                } else if ( !contractGood( mv, ma ) ) {
                    fail( "charger granted something else" );
                } else {
                    enter( PD_SETTLE );
                }
            } else if ( elapsed > TRANSITION_MS ) {
                fail( "charger never got to 20 V" );
            }
            break;

        case PD_SETTLE: {
            // behind the vbus switch, so this also proves the switch closed
            float volts = coilSupplyVolts();
            bool ok = volts >= ARM_MIN_VOLTS && volts <= ARM_MAX_VOLTS && gpioRead( COIL_FAULT_N );
            good = ok ? good + 1 : 0;
            if ( good >= GOOD_POLLS ) {
                if ( !readContract( &mv, &ma ) || !contractGood( mv, ma ) ) {
                    fail( "lost the 20 V contract" );
                    break;
                }
                printf("pd: %d mV %d mA, measured %d mV, coils armed\n", mv, ma, (int)( volts * 1000.0f ));
                lastFailure = 0;
                contractAt = now;
                enter( PD_ARMED );
                gpioWrite( COIL_ENABLE, 1 );
            } else if ( elapsed > SETTLE_MS ) {
                fail( gpioRead( COIL_FAULT_N ) ? "no 20 V on the coil supply" : "coil over-current fault" );
            }
            break; }

        case PD_ARMED:
            watch( now );
            break;

        case PD_RETRY:
            if ( elapsed > RETRY_MS ) {
                enter( handle < 0 ? PD_FIND : PD_WAIT_READY );
            }
            break;

        default:
            break;
    }
}

bool pdCoilsArmed(void) {
    return state == PD_ARMED;
}

void pdStop(void) {
    disarm();
    enter( PD_STOPPED );
}

void pdInit(void) {
    printf("pdInit()\n");
    gpioSetMode( COIL_ENABLE, PI_OUTPUT );
    disarm();
    gpioSetMode( COIL_FAULT_N, PI_INPUT );
    gpioSetPullUpDown( COIL_FAULT_N, PI_PUD_OFF ); // 10k pull-up on the board

    handles[0] = i2cOpen( 0/*i2cBus*/, 0x28/*i2cAddr*/, 0/*i2cFlags*/ );
    handles[1] = i2cOpen( 0/*i2cBus*/, 0x29/*i2cAddr*/, 0/*i2cFlags*/ );
    enter( PD_FIND );

    // wait here, before the lamps and amps load the supply: a sink has to stay
    // light while the voltage changes
    uint32_t start = getSysTime();
    while ( !pdCoilsArmed() && (uint32_t)( getSysTime() - start ) < BOOT_MS ) {
        pdDrive();
        usleep( 100 );
    }
}
