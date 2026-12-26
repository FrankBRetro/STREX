; hands a mouse packet to the system, as the keyboard's interrupt does: for RXPLAT.C, with Supexec
	section	text
_mouse_give:
	movem.l	d2-d7/a2-a6,-(sp)
	move.w	sr,-(sp)
	or.w	#$700,sr
	lea	_mouse_packet,a0
	move.l	a0,-(sp)
	move.l	_mouse_vector,a1
	jsr	(a1)
	addq.l	#4,sp
	move.w	(sp)+,sr
	movem.l	(sp)+,d2-d7/a2-a6
	rts
