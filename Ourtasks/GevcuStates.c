/******************************************************************************
* File Name          : GevcuStates.c
* Date First Issued  : 07/01/2019
* Description        : States in Gevcu function w STM32CubeMX w FreeRTOS
*******************************************************************************/

#include "FreeRTOS.h"
#include "task.h"
#include "cmsis_os.h"
#include "malloc.h"
#include "ADCTask.h"
#include "adctask.h"
#include "LEDTask.h"
#include "GevcuEvents.h"
#include "GevcuStates.h"
#include "GevcuTask.h"
#include "calib_control_lever.h"
#include "contactor_control.h"
#include "yprintf.h"
#include "lcdprintf.h"
#include "gevcu_idx_v_struct.h"
#include "morse.h"
#include "adcparamsinit.h"
#include "lcdmsg.h"
#include "dmoc_control.h"
#include "dm1_idx_v_struct.h"
#include "control_law_v0.h"
#include "control_law_v1.h"
#include "control_law_v2.h"
#include "control_law_v3.h"
#include "LcdTask.h"
#include "LcdmsgsetTask.h"
#include "dm1_idx_v_struct.h"
#include "mc_state_send.h"

#define GEVCULCDMSGDELAY 32 // Minimum number of time ticks between LCD msgs
#define GEVCULCDMSGLONG (128*30) // Very long delay

extern struct LCDI2C_UNIT* punitd4x20; // Pointer LCDI2C 4x20 unit
extern uint8_t deh_rig; // 3 == deh's f4 detected; not 3 == someone else's f4 



/* Flag queue LCD msg only once. defaultTask will call these lcdprintf functions. */
static uint8_t msgflag = 0; // 0 = send; 1 = don't send
static uint8_t msgslow = 0; // Counter for pacing repeated msgs

/* *************************************************************************
 * void update_state(uint8_t major, uint8_t substate);
 * @brief	: Update MC state and sende CAN msg.
 * @param	: major - Major state (docs_common/defines/see mc_state_defines.h
 * @param   : substate - Substate
 * *************************************************************************/
void update_state(uint8_t major, uint8_t substate)
{
	gevcufunction.launchstate.state    = major;    // Next MAJOR state
	gevcufunction.launchstate.substate = substate; // SUBSTATE Transition  
	mc_state_send_can(); // Sends CAN msg with states
	return;
}

/* *************************************************************************
 * void payloadfloat(uint8_t *po, float f);
 *	@brief	: Convert float to bytes and load into payload
 * @param	: po = pointer to payload byte location to start (Little Endian)
 * *************************************************************************/
void payloadfloat(uint8_t *po, float f)
{
	union FF
	{
		float f;
		uint8_t ui[4];
	}ff;
	ff.f = f; 

	*(po + 0) = ff.ui[0];
	*(po + 1) = ff.ui[1];
	*(po + 2) = ff.ui[2];
	*(po + 3) = ff.ui[3];
	return;
}
/* *************************************************************************
 * void GevcuStates_GEVCU_INIT(void);
 * @brief	: Initialization sequence: One Time Only
 * *************************************************************************/
//  20 chars will over-write all display chars from previous msg:       12345678901234567890
static void lcdi2cmsg1(union LCDSETVAR u){lcdi2cputs(&punitd4x20,           GEVCUTSK,0,"GEVCU_INT           ");}
static void lcdi2cmsg2a(union LCDSETVAR u){lcdi2cputs(&punitd4x20,           GEVCUTSK, 0,"SWITCH TO SAFE      ");}// LCD i2c

static uint8_t lmode_init; // Init switch

 /* LCDI2C 4x20 msg. */
static struct LCDMSGSET lcdi2cfunc;

void GevcuStates_GEVCU_INIT(void)
{	
//	void (*ptr2)(void); // Pointer to queue LCD msg
	struct SWITCHPTR* p;

	uint8_t loopctr = 0;

   switch (gevcufunction.launchstate.substate)
   {
	case MCS_INIT_OTO: // Cycle Safe/Active sw.

	/* Control law mode. Selection hard coded. */
	dmocctl[0].lmode = 0;	
	lmode_init = 0;	

		/* Wait for task that instantiates the LCD display. */
		while ((punitd4x20 == NULL) && (loopctr++ < 10)) osDelay(10);
  		if (punitd4x20 == NULL) morse_trap(235);

		msgflag = 0; // One-msg flag, JIC

		/* Wait for calib_control_lever.c to complete calibrations. */
		if (flag_clcalibed == 0) 
			break;

		/* Queue LCD msg to be sent once. */
		if (msgflag == 0)
		{ 
			msgflag = 1; // Don't keep banging away with the same msg

			// LCD I2C unit msg
			lcdi2cfunc.ptr = lcdi2cmsg1;
			// Place ptr to struct w ptr 
		 	if (LcdmsgsetTaskQHandle != NULL)
	  	  		xQueueSendToBack(LcdmsgsetTaskQHandle, &lcdi2cfunc, 0);
		}

		/* Update LED with SAFE/ACTIVE switch status. */
		p = gevcufunction.psw[PSW_PR_SAFE];
		gevcufunction.safesw_prev = p->db_on;
		switch (p->db_on)
		{
		case 1:
	      led_safe.mode = 0; // LED_SAFE off
			break;
			
		case 2:
	      led_safe.mode = 1; // LED_SAFE on
			break;
		}
		xQueueSendToBack(LEDTaskQHandle,&led_safe,portMAX_DELAY);
		msgflag = 0; // Allow next LCD msg to be sent once

		update_state(MC_INIT, MCS_INIT_WAIT); // Update state and send CAN msg
		// OLD: gevcufunction.substateA = GISA_WAIT;
		break;

	case MCS_INIT_WAIT: // OLD: GISA_WAIT: // More OTO to do here?
		if (gevcufunction.psw[PSW_PR_SAFE]->db_on == SWP_OPEN )
		{ // Here SAFE/ACTIVE switch is in ACTIVE position
			if (msgflag == 0)
			{ 
				msgflag = 1; // Don't keep banging away with the same msg
				lcdi2cfunc.ptr = lcdi2cmsg2a;
				if (LcdmsgsetTaskQHandle != NULL)
	 		   		xQueueSendToBack(LcdmsgsetTaskQHandle, &lcdi2cfunc, 0);
			}
			break;
		}

		/* Transition into safe mode,. */
		msgflag = 0; // Allow next LCD msg to be sent once
		msgslow = 255; // Pacing counter 

		update_state(MC_SAFE, MCS_SAFE_XXTO); // Update state and send CAN msg
		// OLD: gevcufunction.state = GEVCU_SAFE_TRANSITION;
		break;

	default:
		morse_trap(416);
		break;
   }
	return;
}
/* *************************************************************************
 * void GevcuStates_GEVCU_SAFE_TRANSITION(void);
 * @brief	: Peace and quiet, waiting for hapless Op.
 * *************************************************************************/
//  20 chars will over-write all display chars from previous msg:             12345678901234567890
static void lcdi2cmsg3a(union LCDSETVAR u){lcdi2cputs(&punitd4x20,GEVCUTSK,0,"GEVCU_SAFE_TRANSITIO");}
#if 0
static void lcdi2cmsg3b(union LCDSETVAR u){lcdi2cputs(&punitd4x20,GEVCUTSK,0,"WAIT CONTACTOR OPEN ");}
static void lcdi2cmsg3c(union LCDSETVAR u){lcdi2cputs(&punitd4x20,GEVCUTSK,0,"CONTACTOR NO-RESPONS");}
static void lcdi2cmsg3d(union LCDSETVAR u){lcdi2cputs(&punitd4x20,GEVCUTSK,0,"CONTACTOR NOT INITed");}
#endif

/* SUBSTATE of MAJOR state: SAFE */
void GevcuStates_GEVCU_SAFE_TRANSITION(void)
{
//	void (*ptr2)(void) = &lcdmsg3; // LCD msg pointer

	if (msgflag == 0)
	{ 
		msgflag = 1; // Don't keep banging away with the same msg
		lcdi2cfunc.ptr = lcdi2cmsg3a; 
		 if (LcdmsgsetTaskQHandle != NULL)
	    	xQueueSendToBack(LcdmsgsetTaskQHandle, &lcdi2cfunc, 0);
	}
	led_safe.mode    = LED_BLINKFAST; // LED_SAFE blinking
	led_arm_pb.mode  = LED_OFF; // ARM Pushbutton LED
	led_arm.mode     = LED_OFF; // ARM LED
	led_prep_pb.mode = LED_OFF; // PREP Pushbutton LED
	led_prep.mode    = LED_OFF; // PREP LED
	xQueueSendToBack(LEDTaskQHandle, &led_safe   ,portMAX_DELAY);
	xQueueSendToBack(LEDTaskQHandle, &led_arm_pb ,portMAX_DELAY);
	xQueueSendToBack(LEDTaskQHandle, &led_arm    ,portMAX_DELAY);
	xQueueSendToBack(LEDTaskQHandle, &led_prep_pb,portMAX_DELAY);
	xQueueSendToBack(LEDTaskQHandle, &led_prep   ,portMAX_DELAY);

	/* Request contactor to DISCONNECT. */
	cntctrctl.req = CMDRESET;

#if 0
	if (deh_rig != 3) // deh's rig skips contactor check
	{ // Here, the rig is assumed to have a contactor active
		if (cntctrctl.nrflag != 0)
		{ // Here, contactor is not responding
			msgslow += 1;
			if (msgslow >= 48)
			{ 
				msgslow = 0;
				lcdi2cfunc.ptr = lcdi2cmsg3c; 
	   		xQueueSendToBack(LcdmsgsetTaskQHandle, &lcdi2cfunc, 0);
	  	}
			return;
		}

		if ((cntctrctl.cmdrcv & 0xf) == OTOSETTLING)
		{ // Waiting for contactor initialization "settling"
			msgslow += 1;
			if (msgslow >= 48)
			{ 
				msgslow = 0;
				lcdi2cfunc.ptr = lcdi2cmsg3d; 
	   			xQueueSendToBack(LcdmsgsetTaskQHandle, &lcdi2cfunc, 0);
	   		}
			return;
		}

		/* Wait until contactor shows DISCONNECTED state. */
		if ((cntctrctl.cmdrcv & 0xf) != DISCONNECTED)
		{ 
			if (msgflag == 1)
			{
				if (LcdmsgsetTaskQHandle != NULL) 
				{
					lcdi2cfunc.ptr = lcdi2cmsg3b; 
		    		xQueueSendToBack(LcdmsgsetTaskQHandle, &lcdi2cfunc, 0);
		    		msgflag = 2;
		    	}
		    }
		}
		return;
	}
#endif
   	led_safe.mode    = LED_ON;
	xQueueSendToBack(LEDTaskQHandle, &led_safe   ,portMAX_DELAY);
	msgflag = 0; // Allow next LCD msg to be sent once

	// OLD: gevcufunction.state = GEVCU_SAFE;
	update_state(MC_SAFE, MCS_SAFE_MAIN); // Update state and send CAN msg
	return;
}
/* *************************************************************************
 * void GevcuStates_GEVCU_SAFE(void);
 * @brief	: Peace and quiet, waiting for hapless Op.
 * *************************************************************************/
//  20 chars will over-write all display chars from previous msg:       12345678901234567890
//static void lcdmsg4   (void)             {lcdprintf (&gevcufunction.pbuflcd3,GEVCUTSK,0,"GEVCU_SAFE          ");}
static void lcdi2cmsg4(union LCDSETVAR u){lcdi2cputs(&punitd4x20,           GEVCUTSK,0,"GEVCU_SAFE          ");}

void GevcuStates_GEVCU_SAFE(void)
{
   switch(gevcufunction.launchstate.substate)
   {
   case MCS_SAFE_XXTO: // Transition to SAFE
   	GevcuStates_GEVCU_SAFE_TRANSITION();
   	break;

   case MCS_SAFE_MAIN:
	if (msgflag == 0)
	{ 
		msgflag = 1; // Don't keep banging away with the same msg
		lcdi2cfunc.ptr = lcdi2cmsg4;
		if (LcdmsgsetTaskQHandle != NULL)
	    	xQueueSendToBack(LcdmsgsetTaskQHandle, &lcdi2cfunc, 0);
	}
		
	if (gevcufunction.psw[PSW_PR_SAFE]->db_on == SWP_OPEN )
	{ // Here SAFE/ACTIVE switch is in ACTIVE position
		msgflag = 0; // Allow next LCD msg to be sent once

		// OLD: gevcufunction.state = GEVCU_ACTIVE_TRANSITION;
		update_state(MC_PREP, MCS_PREP_XXTO); // Update state and send CAN msg

		led_safe.mode = LED_OFF; // LED_SAFE off
		xQueueSendToBack(LEDTaskQHandle,&led_safe,portMAX_DELAY);

		led_prep.mode = LED_BLINKFAST; // PREP Pushbutton LED fast blink mode
		xQueueSendToBack(LEDTaskQHandle,&led_prep,portMAX_DELAY);

		/* Request contactor to CONNECT. */
		cntctrctl.req = CMDCONNECT;

		/* Set the last received contactor response to bogus. */
		cntctrctl.cmdrcv = 0x8f; // Connect cmd w bogus response code
	}
	break;
   }
	return;
}
/* *************************************************************************
 * void GevcuStates_GEVCU_ACTIVE_TRANSITION(void);
 * @brief	: Contactor & DMOC are ready. Keep fingers to yourself.
 * *************************************************************************/
//  20 chars will over-write all display chars from previous msg:       12345678901234567890
//static void lcdmsg5   (void)             {lcdprintf (&gevcufunction.pbuflcd3,GEVCUTSK,0,"GEVCU_ACTIVE_TRANSIT");}
static void lcdi2cmsg5(union LCDSETVAR u){lcdi2cputs(&punitd4x20,           GEVCUTSK,0,"GEVCU_PREP TRANSITIO");}

void GevcuStates_GEVCU_ACTIVE_TRANSITION(void)
{
	if (msgflag == 0)
	{ 
		msgflag = 1; // Don't keep banging away with the same msg
		lcdi2cfunc.ptr = lcdi2cmsg5;
		// Place ptr to struct w ptr 
		 if (LcdmsgsetTaskQHandle != NULL)
	    	xQueueSendToBack(LcdmsgsetTaskQHandle, &lcdi2cfunc, 0);
	}

	if (gevcufunction.psw[PSW_PR_SAFE]->db_on == SWP_CLOSE)
	{ // Here SAFE/ACTIVE switch is now in SAFE (CLOSE) position
		/* Go back into safe mode,. */
		msgflag = 0; // Allow next LCD msg to be sent once

		// OLD: gevcufunction.state = GEVCU_SAFE_TRANSITION;
		update_state(MC_SAFE, MCS_SAFE_XXTO); // Update state and send CAN msg
		return;
	}

	if (deh_rig != 3)
	{
		/* Wait for CONNECTED. */
		if ((cntctrctl.cmdrcv & 0xf) != CONNECTED)
		{ // Put a stalled loop timeout here?
			cntctrctl.req = CMDCONNECT;
			return;
		}
	}

	/* Contactor connected. */

	led_prep_pb.mode = LED_OFF; // PREP Pushbutton off
	xQueueSendToBack(LEDTaskQHandle,&led_prep,portMAX_DELAY);

	led_prep.mode = LED_ON; // PREP state led on
	xQueueSendToBack(LEDTaskQHandle,&led_prep,portMAX_DELAY);

	led_arm_pb.mode = LED_BLINKFAST; // ARM Pushbutton LED fast blink mode
	xQueueSendToBack(LEDTaskQHandle,&led_arm_pb,portMAX_DELAY);

	msgflag = 0; // Allow next LCD msg to be sent once

	// OLD: gevcufunction.state = GEVCU_ACTIVE;
	update_state(MC_PREP, MCS_PREP_MAIN); // Update state and send CAN msg	
	return;
}
/* *************************************************************************
 * void GevcuStates_GEVCU_ACTIVE(void);
 * @brief	: Contactor & DMOC are ready. Keep fingers to yourself.
 * *************************************************************************/
/*
	NOTE: ==== GEVCU_ACTIVE and PREP are the same. see "docs_common/defines/mc_state_defines.h"
*/
//  20 chars will over-write all display chars from previous msg:       12345678901234567890
//static void lcdmsg6   (void)             {lcdprintf (&gevcufunction.pbuflcd3,GEVCUTSK,0,"GEVCU_ACTIVE        ");}
static void lcdi2cmsg6(union LCDSETVAR u){lcdi2cputs(&punitd4x20,           GEVCUTSK,0,"GEVCU_PREP          ");}


void GevcuStates_GEVCU_ACTIVE(void)
{
   switch(gevcufunction.launchstate.substate)
   {
   case MCS_PREP_XXTO: // Transition to ACTIVE
   	GevcuStates_GEVCU_ACTIVE_TRANSITION();
   	break;

   case MCS_PREP_MAIN: //    	
	if (msgflag == 0)
	{ 
		msgflag = 1; // Don't keep banging away with the same msg
		lcdi2cfunc.ptr = lcdi2cmsg6;
		// Place ptr to struct w ptr 
		 if (LcdmsgsetTaskQHandle != NULL)
	    	xQueueSendToBack(LcdmsgsetTaskQHandle, &lcdi2cfunc, 0);
	}

	if (gevcufunction.psw[PSW_PR_SAFE]->db_on == SWP_CLOSE )
	{ // Here SAFE/ACTIVE switch is in ACTIVE position

		// OLD: gevcufunction.state = GEVCU_SAFE_TRANSITION;
		update_state(MC_SAFE, MCS_SAFE_XXTO); // Update state and send CAN msg		
		msgflag = 0; // Allow next LCD msg to be sent once
		return;
	}	

	/* Wait for ARM pushbutton to be pressed. */	
	if (gevcufunction.psw[PSW_PB_ARM]->db_on != SW_CLOSED)
		return;
	
	/* Here, ARM_PB pressed, requesting ARMed state. */
	led_arm_pb.mode = LED_ON; // ARM Pushbutton LED
	xQueueSendToBack(LEDTaskQHandle,&led_arm_pb,portMAX_DELAY);

	led_prep.mode = LED_OFF; // PREP state LED
	xQueueSendToBack(LEDTaskQHandle,&led_prep,portMAX_DELAY);

	msgflag = 0; // Allow next LCD msg to be sent once
	// OLD: gevcufunction.state = GEVCU_ARM_TRANSITION;
	update_state(MC_ARMED, MCS_ARMED_XXTO); // Update state and send CAN msg
	return;
   }
}
/* *************************************************************************
 * void GevcuStates_GEVCU_ARM_TRANSITION(void);
 * @brief	: Do everything needed to get into state
 * *************************************************************************/
//  20 chars will over-write all display chars from previous msg:             12345678901234567890
static void lcdi2cmsg7(union LCDSETVAR u){lcdi2cputs(&punitd4x20, GEVCUTSK,0,"ARM: MOVE CL ZERO   ");}
static void lcdi2cmsg8(union LCDSETVAR u){lcdi2cputs(&punitd4x20, GEVCUTSK,0,"GEVCU_ARM           ");}

void GevcuStates_GEVCU_ARM_TRANSITION(void)
{ 
	/* Make sure Op has CL in zero position. */
	if (clfunc.curpos > 0)
	{
		if (msgflag == 0)
		{
			msgflag = 1; // Don't keep banging away with the same msg
			lcdi2cfunc.ptr = lcdi2cmsg7;
			// Place ptr to struct w ptr 
	 		if (LcdmsgsetTaskQHandle != NULL)
    		xQueueSendToBack(LcdmsgsetTaskQHandle, &lcdi2cfunc, 0);
    		update_state(MC_ARMED, MCS_ARMED_MVCL); // Update state and send CAN msg
		}
		return;
	}
	lcdi2cfunc.ptr = lcdi2cmsg8;
	 if (LcdmsgsetTaskQHandle != NULL)
    	xQueueSendToBack(LcdmsgsetTaskQHandle, &lcdi2cfunc, 0);

	led_arm_pb.mode = LED_OFF; // ARM Pushbutton LED
	xQueueSendToBack(LEDTaskQHandle,&led_arm_pb,portMAX_DELAY);

	led_prep.mode = LED_OFF; // PREP state LED
	xQueueSendToBack(LEDTaskQHandle,&led_prep,portMAX_DELAY);

	led_arm.mode = LED_ON; // ARM state LED
	xQueueSendToBack(LEDTaskQHandle,&led_arm,portMAX_DELAY);

	msgflag = 0; // Allow next LCD msg to be sent once

	// OLD: gevcufunction.state = GEVCU_ARM;
	update_state(MC_ARMED, MCS_ARMED_MAIN); // Update state and send CAN msg
	return;
}
/* *************************************************************************
 * void GevcuStates_GEVCU_ARM(void);
 * @brief	: Contactor & DMOC are ready. Keep fingers out of the gears.
 * *************************************************************************/
void GevcuStates_GEVCU_ARM(void)
{
    switch(gevcufunction.launchstate.substate)
   {
   case MCS_ARMED_XXTO: // Transition to ACTIVE
   	GevcuStates_GEVCU_ARM_TRANSITION();
   	break;

	case MCS_ARMED_MVCL: // Move CL to zero before ARMED and ready
		GevcuStates_GEVCU_ARM_TRANSITION();
		break;   	

   case MCS_ARMED_MAIN: // All is ready.
     	  	GevcuStates_GEVCU_ARM_TRANSITION();
   	break;

led_arm.mode = LED_ON; // ARM state LED
xQueueSendToBack(LEDTaskQHandle,&led_arm,portMAX_DELAY);	
	if (gevcufunction.psw[PSW_PR_SAFE]->db_on == SWP_CLOSE )
		
	{ // Here SAFE/ACTIVE switch is in ACTIVE position
		// OLD: gevcufunction.state = GEVCU_SAFE_TRANSITION;
		update_state(MC_SAFE, MCS_SAFE_XXTO); // Update state and send CAN msg	

		msgflag = 0; // Allow next LCD msg to be sent once
		return;
	}

	/* Pressing PREP returns to ACTIVE, (not armed) state. */
	if (gevcufunction.psw[PSW_PB_PREP]->db_on == SW_CLOSED)
	{
		led_prep.mode = LED_ON; // PREP state led on
		xQueueSendToBack(LEDTaskQHandle,&led_prep,portMAX_DELAY);

		led_arm.mode = LED_OFF; // ARM state LED
		xQueueSendToBack(LEDTaskQHandle,&led_arm,portMAX_DELAY);

		/* Set DMOC torque to zero. */
		dmocctl[0].ftorquereq = 0;

		/* Be sure to update LCD msg. */
		msgflag = 0;

		// OLD: gevcufunction.state = GEVCU_ACTIVE_TRANSITION;
		update_state(MC_PREP, MCS_PREP_XXTO); // Update state and send CAN msg
		return;		
	}

/* Compute torque request when the GevcuEvents_04 handling of the
      timer notification called dmoc_control_time, and dmoc_control_time
      set the sendflag, indicating it is time to send the three CAN msgs. The
		sending is executed via the call in GevcuUpdates to dmoc_control_CANsend,
      which sends the msgs "if" the Gevcu state is ARM. dmoc_control_CANsend 
		resets the sendflag.
		Net-- a new torque request is only computed when it is needed.
 	*/
	if (dmocctl[0].sendflag != 0)
	{ // Initialize params for this mode
	   if (lmode_init == 0)
	   { // Initialize parameters if a new selection was made.
	      lmode_init = 1;
	      dm1_idx_v_struct_hardcode_params(&dmocctl[0].lc, dmocctl[0].lmode);

	      if (lmode_init== DMOCMODE_LAW2_SPEEDLOCK)
		      dmoc_control_init(&dmocctl[0], DMOC_MODESPEED);
		else		      
	      	dmoc_control_init(&dmocctl[0], DMOC_MODETORQUE);
	   }
	   switch(dmocctl[0].lmode)
	   {
	    case DMOCMODE_LAW0_MANUAL: // 0 Default: Manual. CL controls torque.
		control_law_v0_calc(&dmocctl[0]);
	      break;

	   case DMOCMODE_LAW1_CLOSEDLOOP: // 1 Original pi_loop2 PID speed control  
		control_law_v1_calc(&dmocctl[0]);
	      break;

	   case DMOCMODE_LAW2_SPEEDLOCK: // 2 CL scales speed; pushbutton locks speed
		control_law_v2_calc(&dmocctl[0]);
	      break;

	   case DMOCMODE_LAW3_AUTOINERTIA: // 3 Back & forth for inertia measurement
		control_law_v3_calc(&dmocctl[0]);
	      break;


	   default: // Mode called for does not have initialization code
	      morse_trap (874); // 
	      break;
	   }
	}
  }
  return;
}

