; Time Attack: the HUD's clock (included at the end of boss_rush.asm, at its own address).
; Only the Time Attack ROM image (time_attack.cpp, used while its menu, a run or a replay is
; on) sends the HUD here, so every other game runs exactly the code it ran before. The port
; keeps the time (time_attack.cpp) and puts the clock's eight HUD cells in RAM each frame;
; this draws them with TIME where SCORE is, as Boss Rush does.
;
; RAM (unused by the game; the port writes it only in a Time Attack run):
;   $FFFFFB00  byte  a run (or a replay) is under way: TIME and the clock in the HUD
;   $FFFFFB02  8 words: the clock's cells (00:41.23), as the VDP takes them
; ($FFFB00-$FFFD3F is never used by the game, and the RAM cleared before the title stops short
; of it.)

TaActive	equ	$FFFFFB00
TaCells		equ	$FFFFFB02

	org	$0D1C00

	jmp	(TaHudFrame).l		; $0D1C00
	jmp	(TaHudLevelStart).l	; $0D1C06

; The end of every frame of play ($009812, in place of Boss Rush's HudFrame): the same, and in
; a run TIME and the run's clock where SCORE and the score are.
TaHudFrame:
	tst.b	(TaActive).w
	beq.w	HudFrame
	jsr	(UpdateScore).l
	bclr	#3,(HudDirty).w		; the score's digits
	bsr.s	TaDrawTime
	jmp	(DrawHud).l

; The end of the level start ($009680, in place of Boss Rush's HudLevelStart).
TaHudLevelStart:
	tst.b	(TaActive).w
	beq.w	HudLevelStart
	bsr.s	TaDrawTime
	jmp	($07C3D8).l

TaDrawTime:
	lea	(VDP_Data).l,a1
	move.l	#HudLabel,4(a1)
	move.l	#$802D8022,(a1)		; TIME
	move.l	#$8026801E,(a1)
	move.w	#$800F,(a1)
	move.l	#HudDigits,4(a1)
	lea	(TaCells).w,a2
	moveq	#7,d0
.cell:
	move.w	(a2)+,(a1)
	dbra	d0,.cell
	rts
