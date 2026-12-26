/**
 * @file SecOC.h
 * Secure onboard communication for the Bao ECU, after AUTOSAR SecOC
 *
 * The status PDU carries the low byte of a 32 bit counter and four bytes
 * of an AES-128 CMAC. The top half of the counter steps at power up.
 * ENGINE_ASK and ENGINE_SYNC bring a receiver back in step.
 * ENGINE_GROUP is a MAC over the vehicle PDUs, which have to keep the
 * car's layout.
 *
 * Armstrong Subero 2026
 */
#ifndef SECOC_H
#define SECOC_H

#include "ComStack_Cfg.h"
#include "bao_ecu.h"

#define SECOC_EV_IN_STEP        0x01U
#define SECOC_EV_REFUSED_STATUS 0x02U
#define SECOC_EV_REFUSED_SYNC   0x04U
#define SECOC_EV_STATUS_LOST    0x08U
#define SECOC_EV_REFUSED_GROUP  0x10U

static uint32 secoc_events;
static uint32 secoc_freshness;

/* Events since the last call, for the application to report. */
static inline uint32 SecOC_TakeEvents(void)
{
  uint32 events = secoc_events;

  secoc_events = 0U;
  return events;
}

#if ECU_NODE == ECU_NODE_ENGINE

#include "hardware/rram.h"

#define SECOC_TRIP_BASE     0x603C8000U
#define SECOC_TRIP_MAGIC    0x50495254U
#define SECOC_ANSWER_TICKS  10U

static struct
{
  uint32 magic;
  uint32 trip;
} secoc_trip;

static uint32 secoc_ask_nonce;
static boolean secoc_ask_waiting;
static uint32 secoc_tick;
static uint32 secoc_answered;
static boolean secoc_group_stopped;

/* Stops the group MAC, for a node that has stopped its vehicle PDUs. */
static inline void SecOC_StopGroup(void)
{
  secoc_group_stopped = TRUE;
}

static inline void SecOC_GroupTransmit(void)
{
  uint8 snapshot[ECU_GROUP_BYTES];
  uint8 mac[8];
  PduInfoType out;

  if (secoc_group_stopped)
  {
    return;
  }
  Com_GroupSnapshot(snapshot);
  if (ecu_group_mac(secoc_freshness, snapshot, mac) == 0)
  {
    out.SduDataPtr = mac;
    out.SduLength = 8U;
    PduR_SecOCTransmit(PDU_ENGINE_GROUP, &out);
  }
}

/* A new trip at every power up, so no counter value comes back. */
static inline void SecOC_Init(void)
{
  rram_read(SECOC_TRIP_BASE, (uint8 *)&secoc_trip, sizeof(secoc_trip));
  if (secoc_trip.magic != SECOC_TRIP_MAGIC)
  {
    secoc_trip.magic = SECOC_TRIP_MAGIC;
    secoc_trip.trip = 0U;
  }
  secoc_trip.trip++;
  rram_write(SECOC_TRIP_BASE, (const uint8 *)&secoc_trip,
             sizeof(secoc_trip));
  secoc_freshness = secoc_trip.trip << 16;
}

static inline Std_ReturnType SecOC_IfTransmit(PduIdType id,
                                              const PduInfoType *info)
{
  uint8 secured[8];
  PduInfoType out;
  uint8 i;

  if (id != PDU_ENGINE_STATUS || info->SduLength != 3U || !ecu_key_ready)
  {
    return E_NOT_OK;
  }

  secoc_freshness++;
  if ((secoc_freshness >> 16) != secoc_trip.trip)
  {
    secoc_trip.trip = secoc_freshness >> 16;
    rram_write(SECOC_TRIP_BASE, (const uint8 *)&secoc_trip,
               sizeof(secoc_trip));
  }

  for (i = 0U; i < 3U; i++)
  {
    secured[i] = info->SduDataPtr[i];
  }
  secured[3] = (uint8)secoc_freshness;
  if (ecu_status_mac(pdu_config[id].can_id, secured, secoc_freshness,
                     &secured[4]) != 0)
  {
    return E_NOT_OK;
  }

  out.SduDataPtr = secured;
  out.SduLength = 8U;
  if (PduR_SecOCTransmit(id, &out) != E_OK)
  {
    return E_NOT_OK;
  }
  SecOC_GroupTransmit();
  return E_OK;
}

static inline void SecOC_RxIndication(PduIdType id, const PduInfoType *info)
{
  const uint8 *d = info->SduDataPtr;

  if (id == PDU_ENGINE_ASK)
  {
    secoc_ask_nonce = ((uint32)d[0] << 24) | ((uint32)d[1] << 16)
                      | ((uint32)d[2] << 8) | d[3];
    secoc_ask_waiting = TRUE;
  }
}

/* Every Com tick: answers a waiting question, at most ten a second. */
static inline void SecOC_MainFunctionTx(void)
{
  uint8 sync[8];
  PduInfoType out;

  secoc_tick++;
  if (!secoc_ask_waiting || !ecu_key_ready
      || secoc_tick - secoc_answered < SECOC_ANSWER_TICKS)
  {
    return;
  }
  secoc_ask_waiting = FALSE;
  secoc_answered = secoc_tick;

  if (ecu_sync_pack(sync, secoc_freshness, secoc_ask_nonce) == 0)
  {
    out.SduDataPtr = sync;
    out.SduLength = 8U;
    PduR_SecOCTransmit(PDU_ENGINE_SYNC, &out);
  }
}

/* The key changed. The counter goes on, the cluster asks for it. */
static inline void SecOC_KeyChanged(void)
{
}

#else

#include "hardware/trng.h"

#define SECOC_STATUS_LOST_MS  400U
#define SECOC_ASK_EVERY_MS    200U
#define SECOC_ASK_AFTER_KEY_MS 60U

static uint32 secoc_refused;
static uint8 secoc_refused_pdu[4];
static boolean secoc_in_step;
static boolean secoc_asked;
static boolean secoc_ask_again;
static uint32 secoc_nonce;
static uint64_t secoc_last_ok;
static uint64_t secoc_last_ask;
static boolean secoc_group_due;
static uint32 secoc_group_ok;

/* Checks the group MAC against the vehicle PDUs as last received. */
static inline void SecOC_GroupIndication(const uint8 *d)
{
  uint8 snapshot[ECU_GROUP_BYTES];
  uint8 mac[8];
  uint32 diff = 0U;
  uint8 i;

  if (!secoc_in_step || !secoc_group_due)
  {
    return;
  }
  secoc_group_due = FALSE;
  if (!Com_GroupComplete())
  {
    return;
  }
  Com_GroupSnapshot(snapshot);
  if (ecu_group_mac(secoc_freshness, snapshot, mac) != 0)
  {
    return;
  }
  for (i = 0U; i < 8U; i++)
  {
    diff |= (uint32)(mac[i] ^ d[i]);
  }
  if (diff == 0U)
  {
    Com_GroupCommit();
    secoc_group_ok++;
  }
  else
  {
    secoc_refused++;
    secoc_events |= SECOC_EV_REFUSED_GROUP;
  }
}

static inline void SecOC_Init(void)
{
  trng_init();
}

/* Start over after a key change, with a short wait for the engine */
static inline void SecOC_KeyChanged(void)
{
  secoc_in_step = FALSE;
  secoc_asked = FALSE;
  secoc_ask_again = FALSE;
  secoc_group_due = FALSE;
  secoc_last_ask = millis() - (SECOC_ASK_EVERY_MS - SECOC_ASK_AFTER_KEY_MS);
}

static inline Std_ReturnType SecOC_IfTransmit(PduIdType id,
                                              const PduInfoType *info)
{
  (void)id;
  (void)info;
  return E_NOT_OK;
}

static inline void SecOC_RxIndication(PduIdType id, const PduInfoType *info)
{
  const uint8 *d = info->SduDataPtr;
  PduInfoType authentic;

  if (!ecu_key_ready)
  {
    return;
  }
  if (id == PDU_ENGINE_SYNC)
  {
    if (secoc_asked && ecu_sync_check(d, secoc_nonce, &secoc_freshness))
    {
      secoc_asked = FALSE;
      secoc_ask_again = FALSE;
      secoc_in_step = TRUE;
      secoc_last_ok = millis();
      secoc_events |= SECOC_EV_IN_STEP;
    }
    else
    {
      secoc_refused++;
      secoc_events |= SECOC_EV_REFUSED_SYNC;
    }
    return;
  }

  if (id == PDU_ENGINE_GROUP)
  {
    SecOC_GroupIndication(d);
    return;
  }

  if (id != PDU_ENGINE_STATUS || !secoc_in_step)
  {
    return;
  }

  secoc_group_due = FALSE;
  if (ecu_status_check(d, &secoc_freshness))
  {
    secoc_group_due = TRUE;
    secoc_last_ok = millis();
    authentic.SduDataPtr = (uint8 *)d;
    authentic.SduLength = 3U;
    PduR_SecOCRxIndication(id, &authentic);
  }
  else
  {
    secoc_refused++;
    secoc_ask_again = TRUE;
    secoc_refused_pdu[0] = d[0];
    secoc_refused_pdu[1] = d[1];
    secoc_refused_pdu[2] = d[2];
    secoc_refused_pdu[3] = d[3];
    secoc_events |= SECOC_EV_REFUSED_STATUS;
  }
}

/* Notices a lost status PDU and asks the sender for its counter. */
static inline void SecOC_MainFunctionRx(void)
{
  uint8 ask[4];
  PduInfoType out;

  if (secoc_in_step && millis() - secoc_last_ok > SECOC_STATUS_LOST_MS)
  {
    secoc_in_step = FALSE;
    secoc_events |= SECOC_EV_STATUS_LOST;
  }
  if (!ecu_key_ready)
  {
    return;
  }
  if (secoc_in_step && !secoc_ask_again)
  {
    return;
  }
  if (secoc_last_ask != 0U
      && millis() - secoc_last_ask < SECOC_ASK_EVERY_MS)
  {
    return;
  }

  secoc_nonce = trng_random();
  ask[0] = (uint8)(secoc_nonce >> 24);
  ask[1] = (uint8)(secoc_nonce >> 16);
  ask[2] = (uint8)(secoc_nonce >> 8);
  ask[3] = (uint8)secoc_nonce;
  secoc_asked = TRUE;
  secoc_last_ask = millis();

  out.SduDataPtr = ask;
  out.SduLength = 4U;
  PduR_SecOCTransmit(PDU_ENGINE_ASK, &out);
}

#endif

#endif
