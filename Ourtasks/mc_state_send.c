/******************************************************************************
* File Name          : mc_state_send.c
* Date First Issued  : 12/10/25
* Description        : Send Master Controller States CAN msg
*******************************************************************************/
/*
CANID_MC_STATE; // '26000000','MC',1,5,'U8_U8','MC: Launch state msg'
[0] Major state
  7:3 - Major state
  2:0 - Insert additional state

[1] Substate
  7:3 - Substate state
  2:0 - Insert additional substate

[2] Configuration
  7:2 - reserved
  2:0 - Active drum number - 1 (0 - 7)
*/

#include <stdint.h>

#include "mc_state_send.h"
#include "common_can.h"
#include "gevcu_idx_v_struct.h"
#include "can_iface.h"
#include "CanTask.h"
#include "morse.h"
#include "../../../GliderWinchCommons/embed/svn_common/trunk/db/gen_db.h"


static  int8_t sw_oto = 0; // One time init switch
static struct CANTXQMSG mcstatecan; // CAN msg for sending MC states
static uint32_t statetimectr;

struct LAUNCHSTATE launchstate;

/* ***********************************************************************************************************
 * void mc_state_send_init(uint32_t ctr);
 * @brief	: Prep for sending MC STATES
 * @param	: ctr = sw1ctr time ticks
 ************************************************************************************************************* */
extern struct CAN_CTLBLOCK* pctl0;	// Pointer to CAN1 control block
void mc_state_send_init(uint32_t ctr)
{
	mcstatecan.pctl       = pctl0;   // Control block for CAN module (CAN 1)
	mcstatecan.maxretryct = 8; //
	mcstatecan.bits       = 0;       //
	mcstatecan.can.id     = CANID_MC_STATE; // '26000000','MC',1,5,'U8_U8','MC: Launch state msg'
	mcstatecan.can.dlc    = 3;
	statetimectr = gevcufunction.swtim1ctr + MCSTATE_HBTICKS; // Next ctr time to send.
	return;
}
/* ***********************************************************************************************************
 * void mc_state_send_hb(void);
 * @brief	: Send mc state heartbeats
 ************************************************************************************************************* */
void mc_state_send_hb(void)
{
	if ((int)(statetimectr - gevcufunction.swtim1ctr) > 0) 
		return;

	statetimectr = gevcufunction.swtim1ctr + MCSTATE_HBTICKS; // Next ctr time to send.
	mc_state_send_can();
	return;
}
/* ***********************************************************************************************************
 * void mc_state_send_can(void);
 * @brief	: Timer input to state machine
 ************************************************************************************************************* */
void mc_state_send_can(void)
{
	if (sw_oto == 0)
	{ // One time: init CAN msg fixed data
		sw_oto = 1;
		mc_state_send_init(gevcufunction.swtim1ctr);
	}
	// Update payload
	mcstatecan.can.cd.uc[0] = gevcufunction.launchstate.state;
	mcstatecan.can.cd.uc[1] = gevcufunction.launchstate.substate;
	mcstatecan.can.cd.uc[2] = gevcufunction.launchstate.config;

	// Queue CAN msg
	xQueueSendToBack(CanTxQHandle,&mcstatecan,4);
	return;
}