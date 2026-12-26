/**
 * @file Com.h
 * Com of the Bao ECU, packs signals into PDUs and sends them on time
 * Call it from the main loop only.
 *
 * Armstrong Subero 2026
 */
#ifndef COM_H
#define COM_H

#include "ComStack_Cfg.h"
#include "bao_ecu.h"

static uint8 com_pdu[COM_PDU_COUNT][PDU_MAX_LENGTH];
static uint32 com_rx_count[COM_PDU_COUNT];
static uint32 com_rx_bad_checksum;
static uint32 com_tx_confirmed;
static uint32 com_tick;
static boolean com_pdu_stopped[COM_PDU_COUNT];

/* Last vehicle data sent by the engine, or checked by the cluster */
static uint8 com_group[COM_GROUP_PDUS][PDU_MAX_LENGTH];

/* Next lower bit of a big endian signal, in DBC numbering. */
static inline uint8 com_next_bit(uint8 pos)
{
  return (pos & 7U) == 0U ? (uint8)(pos + 15U) : (uint8)(pos - 1U);
}

static inline void com_pack(uint8 *pdu, const Com_SignalConfigType *sig,
                            uint32 value)
{
  uint8 pos = sig->start_bit;
  uint8 bit;

  for (bit = sig->bit_size; bit > 0U; bit--)
  {
    uint8 mask = (uint8)(1U << (pos & 7U));

    if ((value >> (bit - 1U)) & 1UL)
    {
      pdu[pos >> 3] |= mask;
    }
    else
    {
      pdu[pos >> 3] &= (uint8)~mask;
    }
    pos = com_next_bit(pos);
  }
}

static inline uint32 com_unpack(const uint8 *pdu,
                                const Com_SignalConfigType *sig)
{
  uint8 pos = sig->start_bit;
  uint32 value = 0UL;
  uint8 bit;

  for (bit = 0U; bit < sig->bit_size; bit++)
  {
    value <<= 1;
    if (pdu[pos >> 3] & (1U << (pos & 7U)))
    {
      value |= 1UL;
    }
    pos = com_next_bit(pos);
  }
  return value;
}

static inline uint8 Com_SendSignal(uint8 signal, const void *data)
{
  const Com_SignalConfigType *sig;

  if (signal >= COM_SIGNAL_COUNT)
  {
    return E_NOT_OK;
  }
  sig = &com_signals[signal];
  com_pack(com_pdu[sig->pdu], sig, *(const uint32 *)data);
  return E_OK;
}

static inline uint8 Com_ReceiveSignal(uint8 signal, void *data)
{
  const Com_SignalConfigType *sig;

  if (signal >= COM_SIGNAL_COUNT)
  {
    return E_NOT_OK;
  }
  sig = &com_signals[signal];
  if (sig->pdu < COM_GROUP_PDUS)
  {
    *(uint32 *)data = com_unpack(com_group[sig->pdu], sig);
  }
  else
  {
    *(uint32 *)data = com_unpack(com_pdu[sig->pdu], sig);
  }
  return E_OK;
}

#if ECU_NODE == ECU_NODE_ENGINE

/* What the bus last carried for the vehicle PDUs, for the group MAC. */
static inline void Com_GroupSnapshot(uint8 *out)
{
  uint8 id;
  uint8 i;

  for (id = 0U; id < COM_GROUP_PDUS; id++)
  {
    for (i = 0U; i < 8U; i++)
    {
      *out++ = com_group[id][i];
    }
  }
}

static inline boolean Com_GroupComplete(void)
{
  return TRUE;
}

static inline void Com_GroupCommit(void)
{
}

#else

/* The vehicle PDUs as last received, for the group MAC. */
static inline void Com_GroupSnapshot(uint8 *out)
{
  uint8 id;
  uint8 i;

  for (id = 0U; id < COM_GROUP_PDUS; id++)
  {
    for (i = 0U; i < 8U; i++)
    {
      *out++ = com_pdu[id][i];
    }
  }
}

/* True once every vehicle PDU has been received at least once. */
static inline boolean Com_GroupComplete(void)
{
  uint8 id;

  for (id = 0U; id < COM_GROUP_PDUS; id++)
  {
    if (com_rx_count[id] == 0U)
    {
      return FALSE;
    }
  }
  return TRUE;
}

/* The set just checked becomes the one the signals are read from. */
static inline void Com_GroupCommit(void)
{
  uint8 id;
  uint8 i;

  for (id = 0U; id < COM_GROUP_PDUS; id++)
  {
    for (i = 0U; i < 8U; i++)
    {
      com_group[id][i] = com_pdu[id][i];
    }
  }
}

#endif

/* Stops the periodic sending of one PDU, for a node in its safe state. */
static inline void Com_StopPdu(PduIdType id)
{
  if (id < COM_PDU_COUNT)
  {
    com_pdu_stopped[id] = TRUE;
  }
}

/* Every COM_TICK_MS: sends each PDU whose turn it is. */
static inline void Com_MainFunctionTx(void)
{
  PduInfoType info;
  PduIdType id;

  for (id = 0U; id < COM_PDU_COUNT; id++)
  {
    const Pdu_ConfigType *cfg = &pdu_config[id];

    if (cfg->period == 0U || com_tick % cfg->period != cfg->offset)
    {
      continue;
    }
    if (com_pdu_stopped[id])
    {
      continue;
    }
    if (cfg->checksum)
    {
      com_pdu[id][cfg->length - 1U] =
        ecu_toyota_checksum(cfg->can_id, com_pdu[id], cfg->length);
    }
#if ECU_NODE == ECU_NODE_ENGINE
    if (id < COM_GROUP_PDUS)
    {
      uint8 i;

      for (i = 0U; i < 8U; i++)
      {
        com_group[id][i] = com_pdu[id][i];
      }
    }
#endif
    info.SduDataPtr = com_pdu[id];
    info.SduLength = cfg->length;
    PduR_ComTransmit(id, &info);
  }
  com_tick++;
}

static inline void Com_TxConfirmation(PduIdType id)
{
  (void)id;
  com_tx_confirmed++;
}

static inline void Com_RxIndication(PduIdType id, const PduInfoType *info)
{
  const Pdu_ConfigType *cfg;
  const uint8 *d = info->SduDataPtr;
  PduLengthType i;

  if (id >= COM_PDU_COUNT || info->SduLength != pdu_config[id].length)
  {
    return;
  }
  cfg = &pdu_config[id];
  if (cfg->checksum
      && d[cfg->length - 1U]
         != ecu_toyota_checksum(cfg->can_id, d, cfg->length))
  {
    com_rx_bad_checksum++;
    return;
  }
  for (i = 0U; i < info->SduLength; i++)
  {
    com_pdu[id][i] = d[i];
  }
  com_rx_count[id]++;
}

#endif
