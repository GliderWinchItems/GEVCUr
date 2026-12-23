/******************************************************************************
* File Name          : can_err_send.C
* Date First Issued  : 12/18/25
* Description        : Send CAN err monitoring data
*******************************************************************************/
/*
CANID_CAN_ERR;// 'A2000000','MC',1,1,'U8_U8_U16_U16_U16','System Bus: CAN errors tx/rx'
[0] 
  7   - 1 = TX; 0 = RX
  6:2 - Reserved
  2:0 - CAN number 1,2,3

[1] Reserved

[2:3] FreeRTOS ticks since last sending (0xFFFF limited)

[4:5] Total CAN msgs since last sending (0xFFFF limited)

[6:7] Error ct of CAN msgs since last sending (0xFFFF limited)
*/

#include <stdint.h>

#include "common_can.h"
#include "gevcu_idx_v_struct.h"
#include "can_iface.h"
#include "CanTask.h"
#include "morse.h"
#include "../../../GliderWinchCommons/embed/svn_common/trunk/db/gen_db.h"
#include "can_err_send.h"

static uint32_t can_err_timer;

/* ***********************************************************************************************************
 * void can_err_send_init(struct CAN_CTLBLOCK* pctl);
 * @brief	: Init 
 * @param	: pctl = pointer to CAN control block
 ************************************************************************************************************* */
void can_err_send_init(struct CAN_CTLBLOCK* pctl)
{
	pctl->canerrmsg_tx.pctl = pctl;
	pctl->canerrmsg_tx.maxretryct = 8; //
	pctl->canerrmsg_tx.bits       = 0; //
	pctl->canerrmsg_tx.can.id     = CANID_CAN_ERR;// 'A2000000','MC',1,1,'U8_U8_U16_U16_U16','System Bus: CAN errors tx/rx'
	pctl->canerrmsg_tx.can.dlc    = 8;
	pctl->canerrmsg_tx.can.cd.ull = 0; // All diff's zero.

  // RX is the same as TX up to this point
	pctl->canerrmsg_rx = pctl->canerrmsg_tx;

	// Set identification CAN number and TX/RX
	pctl->canerrmsg_tx.can.cd.uc[0] = (pctl->canidx+1) | 0x80; // CAN number (1-3) | TX
	pctl->canerrmsg_rx.can.cd.uc[0] = (pctl->canidx+1) | 0x00; // CAN number (1-3) | RX

	// Set first report timing
	can_err_timer = gevcufunction.swtim1ctr + CAN_ERR_HBTICKS;

	return;
}
/* ***********************************************************************************************************
 * void can_err_send_hb(struct CAN_CTLBLOCK* pctl);
 * @brief	: Send CAN error report
 * @param : pctl = pointer to CAN control block for CAN module
 ************************************************************************************************************* */
void can_err_send_hb(struct CAN_CTLBLOCK* pctl)
{
	if ((int)(can_err_timer - gevcufunction.swtim1ctr) > 0) 
		return;

	can_err_timer = gevcufunction.swtim1ctr + CAN_ERR_HBTICKS; // Next ctr time to send.
	can_err_send_can(pctl);
	return;
}
/* ***********************************************************************************************************
 * static uint16_t diff(uint32_t hi, uint32_t lo);
 * @brief	: Do difference and saturate to U16
 * @param : hi = running count expected to be higher than lo
 * @param : lo = usually the previous value of hi
 ************************************************************************************************************* */
static uint16_t diff(uint32_t hi, uint32_t lo)
{
	uint32_t diff1 = (hi - lo);
	if (diff1 >= 65535)
		  return (uint16_t)diff1;
	return (uint16_t)diff1;
}

/* ***********************************************************************************************************
 * void can_err_send_can(struct CAN_CTLBLOCK* pctl);
 * @brief	: Compute payloads and send TX and RX CAN error msgs
 * @param : pctl = pointer to CAN control block for CAN module
 ************************************************************************************************************* */
void can_err_send_can(struct CAN_CTLBLOCK* pctl)
{
	uint32_t now = xTaskGetTickCount();
	uint16_t diff_now = diff(now,pctl->canerrct_now_prev);

	// Update payload TX with differences between "now" and previous "now"
	pctl->canerrmsg_tx.can.cd.us[1] = diff_now;
	pctl->canerrmsg_tx.can.cd.us[2] = diff(pctl->canerrct_tx.tot_ct, pctl->canerrct_tx_prev.tot_ct);
	pctl->canerrmsg_tx.can.cd.us[3] = diff(pctl->canerrct_tx.err_ct, pctl->canerrct_tx_prev.err_ct);

	// Update payload RX
	pctl->canerrmsg_rx.can.cd.us[1] = diff_now;
	pctl->canerrmsg_rx.can.cd.us[2] = diff(pctl->canerrct_rx.tot_ct, pctl->canerrct_rx_prev.tot_ct);
	pctl->canerrmsg_rx.can.cd.us[3] = diff(pctl->canerrct_rx.err_ct, pctl->canerrct_rx_prev.err_ct);

	// Save latest TX counts as previous for next cycle
	pctl->canerrct_tx_prev.tot_ct = pctl->canerrct_tx.tot_ct;
	pctl->canerrct_tx_prev.err_ct = pctl->canerrct_tx.err_ct;

	// Save latest RX counts as previous for next cycle
	pctl->canerrct_rx_prev.tot_ct = pctl->canerrct_rx.tot_ct;
	pctl->canerrct_rx_prev.err_ct = pctl->canerrct_rx.err_ct;

// Save RTOS tick time for next cycle
	pctl->canerrct_now_prev = now;
	
	// Queue CAN msg
	xQueueSendToBack(CanTxQHandle,&pctl->canerrmsg_tx,4);
	xQueueSendToBack(CanTxQHandle,&pctl->canerrmsg_rx,4);

	return;
}