; DEV3: RSSI without calibration, physical long-9 password request.
; No new persistent RAM: AR_Y_I is free before serial state 2; TUS_IS bit 5 tracks 9.
        .ORG $010A00
PW_KEY:
        .ASSUME M=1,X=0
        LDA A,KEY
        BBC #$20,TUS_IS,PWK_NEW
        CMP A,#$0F
        BNE PWK_HELD
        CLB #$20,TUS_IS
        LDM #0,TUS_P
        JMP TK_YUT
PWK_HELD:
        CMP A,#'9'
        BEQ PWK_YUT
        CLB #$20,TUS_IS
        LDM #0,TUS_P
        LDA A,KEY
        JMP PW_KEY_CONT
PWK_NEW:
        CMP A,#'9'
        BNE PWK_CONT
        LDA A,MENU
        CMP A,#ST_APRS_ON
        BNE PWK_RELOAD
        LDA A,TUS_P
        BNE PWK_YUT
        LDA A,TIK_32MS
        ORA A,#$80
        STA A,TUS_P
        SEB #$20,TUS_IS
        CLB #$14,TUS_IS
PWK_YUT:
        JMP TK_YUT
PWK_RELOAD:
        LDA A,KEY
PWK_CONT:
        JMP PW_KEY_CONT

PW_TICK:
        .ASSUME M=1,X=0
        BBC #$20,TUS_IS,PWT_NORMAL
        LDA A,TUS_P
        CMP A,#$80
        BCC PWT_STOP
        LDA A,TIK_32MS
        SEC
        SBC A,TUS_P
        AND A,#$7F
        CMP A,#62
        BCC PWT_STOP
        LDA A,MENU
        CMP A,#ST_APRS_ON
        BNE PWT_DONE
        LDA A,RADYO_DURUM
        CMP A,#4
        BCS PWT_STOP
        LDA A,AR_Y_DURUM
        BNE PWT_STOP
        JSR AY_YER
        BCS PWT_STOP
        LDX #0
PWT_SEND:
        LDA A,>PW_MSG,X
        BEQ PWT_DONE
        JSR AY_KOY
        INX
        BRA PWT_SEND
PWT_DONE:
        LDM #1,TUS_P
PWT_STOP:
        LDA A,#0
        RTS
PWT_NORMAL:
        LDA A,TUS_P
        RTS
PW_MSG: .BYTE "PW?",13,10,0

; The existing IP frame carries four printable ASCII bytes, first marked with bit 7.
; PW_DRAW is entered with IRQ masked; IP_SHOW clears parser state and restores IRQ.
PW_DRAW:
        .ASSUME M=1,X=0
        LDA A,TX_I
        AND A,#$7F
        STA A,LCD
        LDA A,TX_I+1
        STA A,LCD+1
        LDA A,TX_UST
        STA A,LCD+2
        LDA A,TX_YARIM
        STA A,LCD+3
        LDA A,#' '
        STA A,LCD+4
        STA A,LCD+5
        STA A,LCD+6
        STA A,LCD+7
        LDM #0,TX_I
        LDM #0,TX_I+1
        LDM #0,TX_UST
        LDM #0,TX_YARIM
        JMP IP_SHOW

RSSI_RESET:
        .ASSUME M=1,X=0
        LDM #0,AR_Y_I
        INC AR_Y_TAM
        RTS

; Every ~32 ms during a buffered frame (at least 8 bytes already arrived).
; Existing ADC routine preserves the normal ADC setup convention. RX IRQ remains enabled.
RSSI_LOOP:
        .ASSUME M=1,X=0
        LDA A,AP_FARK
        BEQ RS_END
        LDA A,AR_Y_DURUM
        BNE RS_END
        BBC #$02,AR_DURUM,RS_END
        LDA A,AR_Y_TAM
        BEQ RS_END
        LDA A,AR_SAY
        CMP A,#8
        BCC RS_END
        LDA A,RADYO_DURUM
        CMP A,#2
        BCC RS_END
        CMP A,#4
        BCS RS_END
        CLM
        LDA A,AR_D
        PHA
        LDY #5
        JSRL $008DC6
        CLM
        PLA
        SEM
        PHP
        SEI
        LDA A,AR_Y_DURUM
        BNE RS_DROP
        LDA A,AR_SAY
        CMP A,#8
        BCC RS_DROP
        LDA A,$002A
        STA A,AR_Y_I
RS_DROP:
        PLP
        SEM
RS_END:
        JMP DG_ZAMAN

; At serial state 1, AR_Y_I contains the latched RSSI. Emit one six-byte line,
; then continue TNC2 on the next main-loop pass. Zero is treated as unavailable.
RSSI_PREFIX:
        .ASSUME M=1,X=0
        LDA A,AR_Y_I
        BEQ RS_CONT
        LDA A,#'R'
        JSR AY_KOY
        LDA A,#':'
        JSR AY_KOY
        LDA A,AR_Y_I
        LSR A
        LSR A
        LSR A
        LSR A
        JSR RS_HEX
        LDA A,AR_Y_I
        AND A,#15
        JSR RS_HEX
        LDA A,#13
        JSR AY_KOY
        LDA A,#10
        JSR AY_KOY
        LDM #0,AR_Y_I
        RTS
RS_CONT:
        LDX #7
        JMP RSSI_CONT
RS_HEX:
        CMP A,#10
        BCC RS_NUM
        CLC
        ADC A,#7
RS_NUM:
        CLC
        ADC A,#'0'
        JMP AY_KOY
