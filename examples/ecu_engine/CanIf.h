/**
 * @file CanIf.h
 * CAN interface of the Bao ECU, maps PDU numbers to CAN identifiers
 *
 * Armstrong Subero 2026
 */
#ifndef CANIF_H
#define CANIF_H

#include "ComStack_Cfg.h"

static uint32 canif_rx_dropped;

static inline Std_ReturnType CanIf_Transmit(PduIdType id,
                                            const PduInfoType *info)
{
  if (id >= PDU_COUNT || info->SduLength != pdu_config[id].bus_length)
  {
    return E_NOT_OK;
  }
  return Can_Write(pdu_config[id].can_id, info->SduDataPtr,
                   (uint8)info->SduLength);
}

static inline void CanIf_TxConfirmation(uint32 can_id)
{
  PduIdType id;

  for (id = 0U; id < PDU_COUNT; id++)
  {
    if (pdu_config[id].can_id == can_id)
    {
      PduR_CanIfTxConfirmation(id);
      return;
    }
  }
}

static inline void CanIf_RxIndication(uint32 can_id, const uint8 *data,
                                      uint8 length)
{
  PduInfoType info;
  PduIdType id;

  for (id = 0U; id < PDU_COUNT; id++)
  {
    if (pdu_config[id].can_id == can_id
        && pdu_config[id].bus_length == length)
    {
      info.SduDataPtr = (uint8 *)data;
      info.SduLength = length;
      PduR_CanIfRxIndication(id, &info);
      return;
    }
  }
  canif_rx_dropped++;
}

#endif
