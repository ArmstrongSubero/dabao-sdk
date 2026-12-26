/**
 * @file ComStack_Cfg.h
 * PDUs and signals of the Bao ECU network, shared by both nodes
 * Vehicle layouts are from opendbc for a Toyota Corolla.
 *
 * Armstrong Subero 2026
 */
#ifndef COMSTACK_CFG_H
#define COMSTACK_CFG_H

#include "ComStack_Types.h"

/* PDUs. The first COM_PDU_COUNT belong to Com. */

#define PDU_WHEEL_SPEEDS  0U
#define PDU_SPEED         1U
#define PDU_ENGINE_RPM    2U
#define PDU_BRAKE         3U
#define PDU_DASH_SPEED    4U
#define PDU_ODOMETER      5U
#define PDU_BODY          6U
#define PDU_ENGINE_STATUS 7U
#define COM_PDU_COUNT     8U

#define PDU_ENGINE_SYNC   8U
#define PDU_ENGINE_ASK    9U
#define PDU_ENGINE_GROUP  10U
#define PDU_KEY_ENGINE    11U
#define PDU_KEY_CLUSTER   12U
#define PDU_COUNT         13U

/* The vehicle PDUs the group MAC covers: the first COM_GROUP_PDUS */
#define COM_GROUP_PDUS    7U

#define PDU_MAX_LENGTH    8U
#define COM_TICK_MS       10U

typedef struct
{
  uint32 can_id;
  uint8 length;      /* length Com sees */
  uint8 bus_length;  /* length on the bus */
  uint8 period;      /* in Com ticks, 0 when not sent by Com */
  uint8 offset;      /* tick inside the period */
  boolean checksum;  /* Toyota checksum in the last byte */
  boolean secured;   /* goes through SecOC */
} Pdu_ConfigType;

static const Pdu_ConfigType pdu_config[PDU_COUNT] =
{
  [PDU_WHEEL_SPEEDS]  = { 0x0AAU, 8U, 8U, 1U,  0U, FALSE, FALSE },
  [PDU_SPEED]         = { 0x0B4U, 8U, 8U, 1U,  0U, TRUE,  FALSE },
  [PDU_ENGINE_RPM]    = { 0x1C4U, 8U, 8U, 1U,  0U, TRUE,  FALSE },
  [PDU_BRAKE]         = { 0x1D3U, 8U, 8U, 10U, 2U, TRUE,  FALSE },
  [PDU_DASH_SPEED]    = { 0x610U, 8U, 8U, 10U, 7U, FALSE, FALSE },
  [PDU_ODOMETER]      = { 0x611U, 8U, 8U, 50U, 8U, FALSE, FALSE },
  [PDU_BODY]          = { 0x620U, 8U, 8U, 50U, 8U, FALSE, FALSE },
  [PDU_ENGINE_STATUS] = { 0x3A0U, 3U, 8U, 10U, 5U, FALSE, TRUE  },
  [PDU_ENGINE_SYNC]   = { 0x3A1U, 8U, 8U, 0U,  0U, FALSE, TRUE  },
  [PDU_ENGINE_ASK]    = { 0x3A2U, 4U, 4U, 0U,  0U, FALSE, TRUE  },
  [PDU_ENGINE_GROUP]  = { 0x3A3U, 8U, 8U, 0U,  0U, FALSE, TRUE  },
  [PDU_KEY_ENGINE]    = { 0x3A4U, 8U, 8U, 0U,  0U, FALSE, FALSE },
  [PDU_KEY_CLUSTER]   = { 0x3A5U, 8U, 8U, 0U,  0U, FALSE, FALSE },
};

/* Signals */

#define SIG_WHEEL_SPEED_FR      0U
#define SIG_WHEEL_SPEED_FL      1U
#define SIG_WHEEL_SPEED_RR      2U
#define SIG_WHEEL_SPEED_RL      3U
#define SIG_SPEED               4U
#define SIG_RPM                 5U
#define SIG_ENGINE_RUNNING      6U
#define SIG_BRAKE_PRESSED       7U
#define SIG_DASH_SPEED          8U
#define SIG_DASH_UNITS          9U
#define SIG_ODOMETER            10U
#define SIG_DOOR_OPEN_FL        11U
#define SIG_DOOR_OPEN_FR        12U
#define SIG_DOOR_OPEN_RR        13U
#define SIG_DOOR_OPEN_RL        14U
#define SIG_PARKING_BRAKE       15U
#define SIG_SEATBELT_UNLATCHED  16U
#define SIG_STATUS_FLAGS        17U
#define SIG_COOLANT             18U
#define SIG_GEAR                19U
#define COM_SIGNAL_COUNT        20U

typedef struct
{
  uint8 pdu;
  uint8 start_bit;
  uint8 bit_size;
} Com_SignalConfigType;

static const Com_SignalConfigType com_signals[COM_SIGNAL_COUNT] =
{
  [SIG_WHEEL_SPEED_FR]     = { PDU_WHEEL_SPEEDS,  6U,  15U },
  [SIG_WHEEL_SPEED_FL]     = { PDU_WHEEL_SPEEDS,  22U, 15U },
  [SIG_WHEEL_SPEED_RR]     = { PDU_WHEEL_SPEEDS,  38U, 15U },
  [SIG_WHEEL_SPEED_RL]     = { PDU_WHEEL_SPEEDS,  54U, 15U },
  [SIG_SPEED]              = { PDU_SPEED,         47U, 16U },
  [SIG_RPM]                = { PDU_ENGINE_RPM,    7U,  16U },
  [SIG_ENGINE_RUNNING]     = { PDU_ENGINE_RPM,    27U, 1U  },
  [SIG_BRAKE_PRESSED]      = { PDU_BRAKE,         3U,  1U  },
  [SIG_DASH_SPEED]         = { PDU_DASH_SPEED,    23U, 8U  },
  [SIG_DASH_UNITS]         = { PDU_DASH_SPEED,    63U, 3U  },
  [SIG_ODOMETER]           = { PDU_ODOMETER,      39U, 32U },
  [SIG_DOOR_OPEN_FL]       = { PDU_BODY,          45U, 1U  },
  [SIG_DOOR_OPEN_FR]       = { PDU_BODY,          44U, 1U  },
  [SIG_DOOR_OPEN_RR]       = { PDU_BODY,          43U, 1U  },
  [SIG_DOOR_OPEN_RL]       = { PDU_BODY,          42U, 1U  },
  [SIG_PARKING_BRAKE]      = { PDU_BODY,          60U, 1U  },
  [SIG_SEATBELT_UNLATCHED] = { PDU_BODY,          62U, 1U  },
  [SIG_STATUS_FLAGS]       = { PDU_ENGINE_STATUS, 7U,  8U  },
  [SIG_COOLANT]            = { PDU_ENGINE_STATUS, 15U, 8U  },
  [SIG_GEAR]               = { PDU_ENGINE_STATUS, 23U, 8U  },
};

#define STATUS_FLAG_CHECK_ENGINE 0x01U
#define STATUS_FLAG_OVERHEAT     0x02U
#define STATUS_FLAG_SELF_TEST    0x04U
#define STATUS_FLAG_SERVICE      0x08U
#define STATUS_FLAG_ENROLLED     0x10U
#define STATUS_FLAG_STAGED       0x20U

/* Calls between the layers */

static inline void Com_RxIndication(PduIdType id, const PduInfoType *info);
static inline void Com_GroupSnapshot(uint8 *out);
static inline boolean Com_GroupComplete(void);
static inline void Com_GroupCommit(void);
static inline void Com_TxConfirmation(PduIdType id);
static inline Std_ReturnType PduR_ComTransmit(PduIdType id,
                                              const PduInfoType *info);
static inline Std_ReturnType PduR_SecOCTransmit(PduIdType id,
                                                const PduInfoType *info);
static inline void PduR_SecOCRxIndication(PduIdType id,
                                          const PduInfoType *info);
static inline void PduR_CanIfRxIndication(PduIdType id,
                                          const PduInfoType *info);
static inline void PduR_CanIfTxConfirmation(PduIdType id);
static inline Std_ReturnType SecOC_IfTransmit(PduIdType id,
                                              const PduInfoType *info);
static inline void SecOC_RxIndication(PduIdType id, const PduInfoType *info);
static inline void KeyM_RxIndication(PduIdType id, const PduInfoType *info);
static inline Std_ReturnType CanIf_Transmit(PduIdType id,
                                            const PduInfoType *info);
static inline void CanIf_RxIndication(uint32 can_id, const uint8 *data,
                                      uint8 length);
static inline void CanIf_TxConfirmation(uint32 can_id);
static inline Std_ReturnType Can_Write(uint32 can_id, const uint8 *data,
                                       uint8 length);

#endif
