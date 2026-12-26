/**
 * @file ComStack_Types.h
 * Types shared by the Bao ECU stack, named after AUTOSAR
 *
 *   application
 *       Com
 *       PduR
 *        |  \
 *        |  SecOC
 *        |  /
 *       CanIf
 *       Can
 *
 * Armstrong Subero 2026
 */
#ifndef COMSTACK_TYPES_H
#define COMSTACK_TYPES_H

#include <stdint.h>

typedef uint8_t uint8;
typedef uint16_t uint16;
typedef uint32_t uint32;
typedef uint8 boolean;
typedef uint8 Std_ReturnType;
typedef uint16 PduIdType;
typedef uint16 PduLengthType;

#ifndef TRUE
#define TRUE  1U
#define FALSE 0U
#endif

#define E_OK     ((Std_ReturnType)0U)
#define E_NOT_OK ((Std_ReturnType)1U)

typedef struct
{
  uint8 *SduDataPtr;
  PduLengthType SduLength;
} PduInfoType;

#define ECU_NODE_ENGINE  1
#define ECU_NODE_CLUSTER 2

#endif
