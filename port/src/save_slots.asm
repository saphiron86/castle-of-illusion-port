; Save Slots: the New Game / Load Game / No Save screen and the slot screens, shown before the
; game's options screen (GameState $08 and $0A). The port decides everything (save_slots.cpp,
; at the top of the game's main loop): which screen, what it says (the whole picture as plane A
; and B cells in SaveMap) and what a button does. The code here sets the screen up as the options
; screen is, copies SaveMap to the planes and runs Mickey on his swing.
;
; At its own address between Hardcore's and co-op's (included by boss_rush.asm).
;
; RAM (unused by the game; $FFFF40-$FFFF5F are cleared with a new game; 6 on: Time Attack's screens):
;   $FFFFFF2B  byte  the game being played saves in this slot (1-3; 0: in none)
;   $FFFFFF2C  long  its id
;   $FFFFFF50  byte  the screen: 0 none, 1-4 the port's, 5 the game's options screen
;   $FFFFFF51  byte  (the port's) going back to the title
;   $FFFFFF52  byte  (the port's) the slot chosen for a new game
;   $FFFFFF53  byte  SaveMap has changed
;   $FFFFFF54  word  where Mickey starts

SaveScreen	equ	$FFFFFF50
SaveDirty	equ	$FFFFFF53
SaveCursorY	equ	$FFFFFF54
SaveMap		equ	$FFFF8000	; 28 rows of 40 words, plane A, then the same for plane B
SaveCursorX	equ	$14
SaveLinks	equ	20		; the swing's chain, links - 1: enough for the lowest place
SaveGrey	equ	$FFFFF7E0	; palette line 3

	org	$0D1800

	jmp	(SaveOptions).l		; $0D1800
	jmp	(SaveFrame).l		; $0D1806
	jmp	(SaveCursor).l		; $0D180C

; GameState_08 ($009E96), the options screen's setup: ours, or its own.
SaveOptions:
	tst.b	(SaveScreen).w
	beq.s	.asBefore
	cmpi.b	#5,(SaveScreen).w
	bne.s	.setup
.asBefore:
	move.w	($FFFFFF08).w,(VDP_Ctrl).l
	jmp	($009E9E).l
.setup:
	move.w	($FFFFFF08).w,(VDP_Ctrl).l	; display off
	cmpi.b	#6,(SaveScreen).w	; Time Attack's screens (6 on) may come from level play:
	bcs.s	.fromTitle		; whole-screen scrolling and no window (the HUD's)
	move.w	#$8B00,(VDP_Ctrl).l
	move.w	#$9100,(VDP_Ctrl).l
	move.w	#$9200,(VDP_Ctrl).l
.fromTitle:
	jsr	(ClearObjects).l
	jsr	(ClearVRAM).l
	lea	($068D04).l,a1
	jsr	($00CF3E).l		; LoadPalette
	lea	($068E74).l,a1
	jsr	($00CF3E).l
	move.l	#$5C5B221F,d0
	jsr	(LoadGraphics).l
	move.l	#$005F5E5D,d0
	jsr	(LoadGraphics).l
	lea	(SaveGrey).w,a1		; what can't be chosen: the font in grey
	lea	SaveGreys(pc),a2
	moveq	#7,d0
.grey:
	move.l	(a2)+,(a1)+
	dbra	d0,.grey
	move.b	#1,(PaletteDirty).w
	move.l	#$40200000,(VDP_Ctrl).l	; < and > in tiles 1 and 2 (the font has none)
	lea	SaveArrows(pc),a2
	moveq	#15,d0
.arrows:
	move.l	(a2)+,(VDP_Data).l
	dbra	d0,.arrows
	move.w	#$C4,($FFFFD400).w	; Mickey on the swing
	move.b	#1,(SaveDirty).w
	jsr	($0095CA).l		; no buttons held
	move.w	($FFFFFF0A).w,(VDP_Ctrl).l
	move.w	#0,(VIntMode).w
	addq.w	#2,(GameState).w
	rts

SaveGreys:
	dc.w	$000,$666,$666,$444,$222,$222,$444,$444,$444,$222,$444,$666,$444,$222,$222,$000

SaveArrows:				; the font's colours: 2 face, 4 shade, F around
	dc.l	$FFFF22FF,$FFF224FF,$FF224FFF,$F224FFFF,$FF224FFF,$FFF224FF,$FFFF224F,$FFFFF44F
	dc.l	$FF22FFFF,$FF224FFF,$FFF224FF,$FFFF224F,$FFF224FF,$FF224FFF,$F224FFFF,$FF44FFFF

; GameState_0A ($009F38), the options screen's frame: ours, or its own.
SaveFrame:
	tst.b	(SaveScreen).w
	beq.s	.asBefore
	cmpi.b	#5,(SaveScreen).w
	bne.s	.ours
.asBefore:
	move.b	(PadPressed).w,d5
	bmi.s	.start
	jmp	($009F40).l
.start:
	jmp	($009FCC).l
.ours:
	tst.b	(SaveDirty).w
	beq.s	.drawn
	clr.b	(SaveDirty).w
	bsr.s	SaveDraw
.drawn:
	jsr	(RunObjects).l
	move.b	#$D1,d0			; no music
	jmp	($009F5C).l

SaveDraw:
	lea	(VDP_Data).l,a2
	lea	(SaveMap).w,a1
	move.l	#cell(0,0),d1
	bsr.s	.plane
	move.l	#$60000003,d1		; plane B ($E000)
.plane:
	moveq	#27,d2
.row:
	move.l	d1,4(a2)
	moveq	#19,d0
.cells:
	move.l	(a1)+,(a2)
	dbra	d0,.cells
	addi.l	#$00800000,d1
	dbra	d2,.row
	rts

; The options cursor's object ($003FC2): on our screens it starts where the port says, and the
; game's own swing (state 4) takes it to the row the port sends it to; otherwise the options'.
SaveCursor:
	tst.b	(SaveScreen).w
	beq.s	.asBefore
	cmpi.b	#5,(SaveScreen).w
	bne.s	.ours
.asBefore:
	jmp	(OptionsWrap).l
.ours:
	tst.b	3(a0)
	beq.s	.first
	cmpi.b	#4,3(a0)
	bne.s	.still
	jmp	($004106).l
.still:
	rts
.first:
	move.l	#$0005D2EE,6(a0)
	move.w	#$100,4(a0)
	move.b	#$12,2(a0)
	move.w	#SaveCursorX,$10(a0)
	move.w	(SaveCursorY).w,$14(a0)
	move.b	#SaveLinks,$26(a0)
	move.b	(OptionRow).w,3(a0)
	addq.b	#1,3(a0)
	jsr	($001D26).l		; SetAnimation0
	move.l	a0,-(a7)
	lea	($FFFFD440).w,a0
	moveq	#SaveLinks,d7
.link:
	move.w	#$C5,(a0)
	move.w	#$100,4(a0)
	move.l	#$0005D2EE,6(a0)
	move.b	#$12,2(a0)
	move.w	#SaveCursorX,$10(a0)
	move.b	#1,3(a0)
	jsr	($001D2A).l		; SetAnimation2
	lea	$40(a0),a0
	dbra	d7,.link
	movea.l	(a7)+,a0
	jmp	($0042A0).l		; the links' heights
