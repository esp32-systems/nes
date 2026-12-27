// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      a03_state.c
//      Purpose :   2A03 processor, its state and when to look at the interrupts
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "cpu2a03.h"
#include "common_module.h"

A03STATE a03 = { .breakAddress = { -1,-1 },.dmaAt = A03_FAR,.nmiAt = A03_FAR,.irqAt = A03_FAR,.eventAt = A03_FAR };

/**
 * @brief      Work out when the core must next look round : at an interrupt (they are seen two cycles after the line changes), at
 *             the machine's event, or at once.
 */
void KEEPINRAM(A03Refresh)(void) {
    const uint32_t now = a03.cycle;
    int32_t wait = (int32_t)(a03.eventAt - now);
    const int32_t nmi = (int32_t)(a03.nmiAt + 2 - now),irq = (int32_t)(a03.irqAt + 2 - now);
    if (nmi < wait) wait = nmi;
    if (!a03.isMasked && irq < wait) wait = irq;
    if (a03.delayed != 0 || a03.single != 0 || a03.hasBreaks || a03.isJammed || a03.isStopping) wait = 0;
    a03.attention = now + ((wait > 0) ? wait : 0);
}

void KEEPINRAM(A03Stop)(void) { a03.isStopping = true;a03.attention = a03.cycle; }
