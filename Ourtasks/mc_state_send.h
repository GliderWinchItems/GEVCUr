/******************************************************************************
* File Name          : mc_state_send.h
* Date First Issued  : 12/10/25
* Description        : Send Master Controller States CAN msg
*******************************************************************************/
#ifndef __MC_STATE_SEND
#define __MC_STATE_SEND

#include "mastercontroller_states.h"

/* Number of sw1tim ticks to give 2/sec HB rate. */
#define MCSTATE_HBTICKS (64)	


/* ***********************************************************************************************************/
 void mc_state_send_hb(void);
 /* @brief	: Send mc state heartbeats
  ***********************************************************************************************************/
 void mc_state_send_can(void);
 /* @brief	: Timer input to state machine
 ************************************************************************************************************* */

#endif