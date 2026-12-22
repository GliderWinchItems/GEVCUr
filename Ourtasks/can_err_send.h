/******************************************************************************
* File Name          : can_err_send.h
* Date First Issued  : 12/18/25
* Description        : Send CAN err monitoring data
*******************************************************************************/
#ifndef __CAN_ERR_SEND
#define __CAN_ERR_SEND


/* Number of sw1tim ticks.  64 -> 2/sec HB (i.e. tx+rx pair of msgs) rate. */
#define CAN_ERR_HBTICKS (64*2)	


/* ***********************************************************************************************************/
 void can_err_send_init(struct CAN_CTLBLOCK* pctl);
 /* @brief	: Init send CAN error msgs
  ***********************************************************************************************************/
void can_err_send_hb(struct CAN_CTLBLOCK* pctl);
/* @brief   : Send CAN error report
 * @param : pctl = pointer to CAN control block for CAN module
 ************************************************************************************************************* */
 void can_err_send_can(struct CAN_CTLBLOCK* pctl);
/* @brief   : Compute payloads and send TX and RX CAN error msgs
 * @param : pctl = pointer to CAN control block for CAN module
 ************************************************************************************************************* */

#endif