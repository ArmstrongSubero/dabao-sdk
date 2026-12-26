/**
 * @file PduR.h
 * PDU router of the Bao ECU, secured PDUs go through SecOC
 *
 * Armstrong Subero 2026
 */
#ifndef PDUR_H
#define PDUR_H

#include "ComStack_Cfg.h"

static inline Std_ReturnType PduR_ComTransmit(PduIdType id,
                                              const PduInfoType *info)
{
  if (id >= COM_PDU_COUNT)
  {
    return E_NOT_OK;
  }
  if (pdu_config[id].secured)
  {
    return SecOC_IfTransmit(id, info);
  }
  return CanIf_Transmit(id, info);
}

static inline Std_ReturnType PduR_SecOCTransmit(PduIdType id,
                                                const PduInfoType *info)
{
  return CanIf_Transmit(id, info);
}

static inline void PduR_CanIfTxConfirmation(PduIdType id)
{
  if (id < COM_PDU_COUNT)
  {
    Com_TxConfirmation(id);
  }
}

static inline void PduR_CanIfRxIndication(PduIdType id,
                                          const PduInfoType *info)
{
  if (id == PDU_KEY_ENGINE || id == PDU_KEY_CLUSTER)
  {
    KeyM_RxIndication(id, info);
  }
  else if (pdu_config[id].secured)
  {
    SecOC_RxIndication(id, info);
  }
  else
  {
    Com_RxIndication(id, info);
  }
}

static inline void PduR_SecOCRxIndication(PduIdType id,
                                          const PduInfoType *info)
{
  Com_RxIndication(id, info);
}

#endif
