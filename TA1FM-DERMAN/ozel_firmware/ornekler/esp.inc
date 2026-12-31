; IP: + eight A..P nibbles. Only borrow TX scratch while TX parser idle.
        .ORG $010700
IP_KEY:
        .ASSUME M=0,X=0
        SEM
        LDA A,KEY
        CMP A,#'d'
        BEQ IP_ASK
        CLM
        JMP AR_TUS
IP_ASK:
        .ASSUME M=1,X=0
        LDA A,NDIGIT
        DEC A
        CLM
        AND A,#15
        TAX
        SEM
        LDA A,DIGITS,X
        LDM #0,NDIGIT
        AND A,#15
        BNE IP_END
        LDA A,AR_Y_DURUM
        BNE IP_END
        JSR AY_YER
        BCS IP_END
        LDX #0
IP_OUT: LDA A,>IP_MSG,X
        BEQ IP_END
        JSR AY_KOY
        INX
        BRA IP_OUT
IP_END: CLM
        CLC
        RTS
IP_MSG: .BYTE "IP?",13,10,0
IP_RX:
        .ASSUME M=1,X=0
        LDA B,TX_DURUM
        BEQ IP_START
        CMP B,#10
        BCC IP_PASS
        CMP B,#21
        BCC IP_PARSE
        BNE IP_PASS
        CMP A,#10
        BEQ IP_RET
        CMP A,#13
        BEQ IP_RET
        LDM #0,TX_DURUM
IP_START:
        CMP A,#'I'
        BNE IP_PASS
        LDA B,TX_ADIM
        BNE IP_PASS
        LDA B,AR_Y_DURUM
        CMP B,#9
        BCS IP_PASS
        BBC #F_AP_KURULU,AP_DURUM,IP_PASS
        LDM #10,TX_DURUM
IP_RET: RTS
IP_PASS:
        JMP TX_BAYT
IP_PARSE:
        CMP B,#10
        BNE IP_COL
        CMP A,#'P'
        BEQ IP_NEXT
        BRA IP_BAD
IP_COL: CMP B,#11
        BNE IP_DATA
        CMP A,#':'
        BEQ IP_NEXT
        BRA IP_BAD
IP_DATA:
        CMP B,#20
        BNE IP_DIG
        CMP A,#13
        BEQ IP_NEXT
        CMP A,#10
        BEQ IP_NEXT
IP_BAD: LDM #$FF,TX_DURUM
        JMP TX_BAYT
IP_NEXT:
        INC TX_DURUM
        RTS
IP_DIG: CMP A,#'A'
        BCC IP_BAD
        CMP A,#'Q'
        BCS IP_BAD
        SEC
        SBC A,#'A'
        CMP B,#12
        BNE IP_N0
        ASL A
        ASL A
        ASL A
        ASL A
        STA A,TX_I
        INC TX_DURUM
        RTS
IP_N0:
        CMP B,#13
        BNE IP_N1
        ORA A,TX_I
        STA A,TX_I
        INC TX_DURUM
        RTS
IP_N1:
        CMP B,#14
        BNE IP_N2
        ASL A
        ASL A
        ASL A
        ASL A
        STA A,TX_I+1
        INC TX_DURUM
        RTS
IP_N2:
        CMP B,#15
        BNE IP_N3
        ORA A,TX_I+1
        STA A,TX_I+1
        INC TX_DURUM
        RTS
IP_N3:
        CMP B,#16
        BNE IP_N4
        ASL A
        ASL A
        ASL A
        ASL A
        STA A,TX_UST
        INC TX_DURUM
        RTS
IP_N4:
        CMP B,#17
        BNE IP_N5
        ORA A,TX_UST
        STA A,TX_UST
        INC TX_DURUM
        RTS
IP_N5:
        CMP B,#18
        BNE IP_N6
        ASL A
        ASL A
        ASL A
        ASL A
        STA A,TX_YARIM
        INC TX_DURUM
        RTS
IP_N6:
        CMP B,#19
        BNE IP_N7
        ORA A,TX_YARIM
        STA A,TX_YARIM
        INC TX_DURUM
        RTS
IP_N7:
        RTS
IP_WORK:
        .ASSUME M=1,X=0
        LDA A,TX_DURUM
        CMP A,#21
        BEQ IP_READY
        JMP TX_ISLE
IP_READY:
        LDA A,RADYO_DURUM
        CMP A,#4
        BCC IP_DRAW
        LDM #0,TX_DURUM
        JMP TX_ISLE
IP_DRAW:
        PHP
        SEI
        LDA A,TX_DURUM
        CMP A,#21
        BEQ IP_OK
        PLP
        JMP TX_ISLE
IP_OK:
        LDA A,TX_I
        CMP A,#$B0
        BCC IP_STD
        CMP A,#$DB
        BCS IP_STD
        JMP PW_DRAW
IP_STD:
        CMP A,#$EE
        BNE IP_NORMAL
        LDX #7
IP_W:   LDA A,>IP_OFF,X
        STA A,LCD,X
        DEX
        BPL IP_W
        JMP IP_SHOW
IP_NORMAL:
        LDA A,TX_I
        LSR A
        LSR A
        LSR A
        LSR A
        STA A,TX_HAM
        CLM
        LDA A,TX_HAM
        AND A,#15
        TAX
        SEM
        LDA A,>IP_TAB,X
        STA A,LCD+0
        LDA A,TX_I
        AND A,#15
        STA A,TX_HAM
        CLM
        LDA A,TX_HAM
        AND A,#15
        TAX
        SEM
        LDA A,>IP_TAB,X
        STA A,LCD+1
        LDA A,TX_I+1
        LSR A
        LSR A
        LSR A
        LSR A
        STA A,TX_HAM
        CLM
        LDA A,TX_HAM
        AND A,#15
        TAX
        SEM
        LDA A,>IP_TAB,X
        STA A,LCD+2
        LDA A,TX_I+1
        AND A,#15
        STA A,TX_HAM
        CLM
        LDA A,TX_HAM
        AND A,#15
        TAX
        SEM
        LDA A,>IP_TAB,X
        STA A,LCD+3
        LDA A,TX_UST
        LSR A
        LSR A
        LSR A
        LSR A
        STA A,TX_HAM
        CLM
        LDA A,TX_HAM
        AND A,#15
        TAX
        SEM
        LDA A,>IP_TAB,X
        STA A,LCD+4
        LDA A,TX_UST
        AND A,#15
        STA A,TX_HAM
        CLM
        LDA A,TX_HAM
        AND A,#15
        TAX
        SEM
        LDA A,>IP_TAB,X
        STA A,LCD+5
        LDA A,TX_YARIM
        LSR A
        LSR A
        LSR A
        LSR A
        STA A,TX_HAM
        CLM
        LDA A,TX_HAM
        AND A,#15
        TAX
        SEM
        LDA A,>IP_TAB,X
        STA A,LCD+6
        LDA A,TX_YARIM
        AND A,#15
        STA A,TX_HAM
        CLM
        LDA A,TX_HAM
        AND A,#15
        TAX
        SEM
        LDA A,>IP_TAB,X
        STA A,LCD+7
IP_SHOW: LDM #0,TX_DURUM
        PLP
        SEM
        LDM #95,AR_GOSTER
        LDM #0,AR_SEC
        CLM
        LDA A,AR_D
        PHA
        JSRL F_LCD
        CLM
        PLA
        SEM
        JMP TX_ISLE
IP_TAB: .BYTE "0123456789 IP-OK"
IP_OFF: .BYTE "WIFI YOK"
