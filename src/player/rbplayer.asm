; RBPLAYER: a rough player of write lists. Dev-only, never packaged. It plays a .RBW
; write list (layout: .claude/skills/extract-sierra-resources/reference/writes/README.md) on an
; OPL3, from extended memory, timed by the real-time clock's periodic interrupt at 1,024 Hz.
;   RBPLAYER <file>   load the song into XMS and stay resident
;   RBPLAYER /P       play it from its start
;   RBPLAYER /W       wait until the song ends; a key stops it instead (and is used up)
;   RBPLAYER /S       stop: the clock let go, every channel it keyed on keyed off
;   RBPLAYER /U       stop, print the play time and what the clock did, and unload
;   RBPLAYER <file> /C:n   the same load, cued by ReBeep: the song plays each time ReBeep's
;                     profile rule n becomes the last to fire, and the first key then stops it
; The command line finds the resident copy through INT 2Dh (AMIS, a signature of its own).
; - The cue (/C:n): ReBeep's profile table (its AMIS function 16h) holds the last rule to fire,
;   PT_STATE. The clock runs from load to unload, and each tick reads it: a change to rule n
;   plays the song. While it plays, INT 09h (chained, the key left for the program) only flags
;   a key press; the next tick stops the song, so every chip write stays in the clock interrupt.
;   ReBeep is loaded, so it owns 105h and 01h. Nothing in ReBeep changes for it.
; - The clock: INT 70h chains to the BIOS first, which acknowledges register C and both
;   interrupt controllers and keeps its own INT 15h waits counting. Then the periodic
;   interrupt is switched back on if the BIOS turned it off; each time is a clock restart.
; - Extended memory: the song passes through a 2 KB buffer in two halves. When playing
;   leaves a half, one XMS move refills it, from the clock interrupt. A flag keeps the
;   interrupt from re-entering while it works; ticks that arrive meanwhile are caught up
;   and counted (late ticks). The interrupt runs on a stack of its own.
; - The chip: OPL3 write timing, as engine/opl.asm's, and about 25 us more after a key-off, a
;   little over one OPL3 sample, so a key-on right after it can't hide it from the chip. 105h and
;   01h are written at /P only when no ReBeep is loaded; 104h never. An unload after such a
;   /P writes 105h = 0, as ReBeep's does: in OPL3 mode an OPL2 program is silent.
; - It never touches the speaker ports 42h, 43h or 61h, which ReBeep traps.
; - 386: the startup part uses 32-bit registers. The resident part uses none (its handlers
;   save only the low halves), only 32-bit memory operands.
; SPDX-License-Identifier: MIT

        cpu     386
        org     100h

%include "opl.inc"
%include "profile.inc"                  ; ReBeep's profile table, and its AMIS functions

; As engine/opl.asm's: status reads after the index write and after the data write.
; startup/opldet.asm sets them by chip; an OPL2 is refused.
OPL2_IDX_READS  equ     6
OPL2_DATA_READS equ     35
OPL3_IDX_READS  equ     2
OPL3_DATA_READS equ     2
KEYOFF_READS    equ     40              ; about 25 us: the AdLib's 23 us is 35 reads

RBW_VERSION     equ     1
RBW_HEADER      equ     16
RBW_MAGIC       equ     1A574252h       ; "RBW", 1Ah
REC_SIZE        equ     4               ; dw delay | bank << 15, db register, db value
HALF_BYTES      equ     1024
HALF_RECS       equ     HALF_BYTES / REC_SIZE
BUF_BYTES       equ     2 * HALF_BYTES
STACK_BYTES     equ     512
CHANNELS        equ     18              ; both banks' B0h-B8h, kept for stop

RTC_INDEX       equ     70h
RTC_DATA        equ     71h
RTC_NMI_OFF     equ     80h             ; index bit 7: NMI masked during the access
RTC_A           equ     0Ah
RTC_B           equ     0Bh
RTC_C           equ     0Ch
RTC_D           equ     0Dh             ; left selected afterwards, with NMI on
RTC_PIE         equ     40h             ; register B: the periodic interrupt
RTC_RATE        equ     06h             ; register A: 1,024 Hz, the BIOS's own rate
PIC1_MASK       equ     21h
PIC2_MASK       equ     0A1h
BDA             equ     40h
BDA_TICKS       equ     6Ch             ; dd the BIOS's 18.2 Hz ticks since midnight
BDA_RTC_WAIT    equ     0A0h            ; bit 0: an INT 15h wait is using the periodic interrupt
DAY_TICKS       equ     1800B0h

; AMIS functions (AH = the multiplex number). Anything else returns AL = 00h.
FN_INSTALLED    equ     00h             ; AL = FFh, CX = version, DX:DI -> signature, then ASCIZ
FN_HOOKS        equ     04h             ; AL = 04h, DX:BX -> db number, dw handler (2Dh last)
FN_STATE        equ     10h             ; AL = FFh, DX:BX -> the stats block (ST_* below)
FN_PLAY         equ     11h             ; BL = 1: write 105h and 01h first. AL = FFh, or 00h
                                        ; when an XMS move failed and nothing plays
FN_STOP         equ     12h             ; AL = FFh
FN_UNINSTALL    equ     13h             ; AL = FFh and BX = the PSP to free, or AL = 00h: refused

STF_PLAYING     equ     01h
STF_ENDED       equ     02h             ; played to its length
STF_PLAYED      equ     04h             ; /P has run
STF_XMS         equ     08h             ; an XMS move failed, so it stopped
STF_KEY         equ     10h             ; a key stopped it (/C:n)

image_start:
        jmp     startup

; ---------------------------------------------------------------- resident

; INT 2Dh. Runs with interrupts off and makes no DOS call; the command line frees the memory.
amis_isr:
        cmp     ah, [cs:amis_id]
        je      .ours
        cmp     word [cs:old2d + 2], 0
        jne     .chain
        cmp     word [cs:old2d], 0
        je      .none
.chain:
        jmp     far [cs:old2d]
.none:
        iret
.ours:
        cli
        cmp     al, FN_INSTALLED
        je      .installed
        cmp     al, FN_HOOKS
        je      .hooks
        cmp     al, FN_STATE
        je      .state
        cmp     al, FN_PLAY
        jb      .unknown
        cmp     al, FN_UNINSTALL
        ja      .unknown
        push    ds
        push    es
        pusha
        push    cs
        pop     ds
        cld
        cmp     al, FN_PLAY
        je      .play
        cmp     al, FN_STOP
        je      .stop
        call    stop
        call    uninstall
        popa
        pop     es
        pop     ds
        jc      .unknown
        mov     bx, [cs:psp]
        mov     al, 0FFh
        iret
.play:
        call    play                    ; BL as the caller gave it
        popa
        pop     es
        pop     ds
        jc      .unknown
        mov     al, 0FFh
        iret
.stop:
        call    stop
        popa
        pop     es
        pop     ds
        mov     al, 0FFh
        iret
.unknown:
        xor     al, al
        iret
.installed:
        mov     al, 0FFh
        mov     cx, 0100h
        mov     dx, cs
        mov     di, ident
        iret
.hooks:
        mov     al, FN_HOOKS
        mov     dx, cs
        mov     bx, hooks
        cmp     byte [cs:cue], 0
        je      .listed
        mov     bx, hooks_cue
.listed:
        iret
.state:
        mov     al, 0FFh
        mov     dx, cs
        mov     bx, stats
        iret

; INT 09h, with /C:n: a key pressed while the song plays is flagged for the clock to stop it.
; Port 60h is only read, and the key goes on to the program.
kbd_isr:
        push    ax
        in      al, 60h
        test    al, 80h
        jnz     .chain                  ; a release, or a prefix
        test    byte [cs:st_flags], STF_PLAYING
        jz      .chain
        mov     byte [cs:key_hit], 1
.chain:
        pop     ax
        jmp     far [cs:old09]

; INT 70h, IRQ 8: the BIOS's handler first, then one tick of the song when it plays, or of the
; cue while it waits.
rtc_isr:
        pushf
        call    far [cs:old70]
        test    byte [cs:st_flags], STF_PLAYING
        jnz     .ours
        cmp     byte [cs:cue], 0
        jne     .ours
        iret
.ours:
        push    ax
        call    rtc_restart
        inc     word [cs:pending]
        cmp     byte [cs:busy], 0
        jne     .out                    ; the copy running below catches this tick up
        mov     byte [cs:busy], 1
        mov     [cs:saved_ss], ss
        mov     [cs:saved_sp], sp
        mov     ax, cs
        mov     ss, ax
        mov     sp, stack_top
        pusha
        push    ds
        push    es
        mov     ds, ax
        cld
.tick:
        dec     word [pending]
        call    cue_tick
        test    byte [st_flags], STF_PLAYING
        jz      .drained
        call    play_tick
        test    byte [st_flags], STF_PLAYING
        jz      .drained
        cmp     word [pending], 0
        je      .back
        inc     dword [st_late]         ; a tick arrived while this one ran
        jmp     .tick
.drained:
        mov     word [pending], 0
.back:
        pop     es
        pop     ds
        popa
        mov     ss, [cs:saved_ss]
        mov     sp, [cs:saved_sp]
        mov     byte [cs:busy], 0
.out:
        pop     ax
        iret

; rtc_restart: the periodic interrupt switched back on when the BIOS turned it off, as it does
; when one of its waits ends (and some BIOSes do on a tick no wait asked for); counted.
; Clobbers AL.
rtc_restart:
        mov     al, RTC_NMI_OFF | RTC_B
        out     RTC_INDEX, al
        in      al, RTC_DATA
        test    al, RTC_PIE
        jnz     .on
        push    ax
        mov     al, RTC_NMI_OFF | RTC_B
        out     RTC_INDEX, al
        pop     ax
        or      al, RTC_PIE
        out     RTC_DATA, al
        inc     dword [cs:st_restarts]
.on:
        mov     al, RTC_D
        out     RTC_INDEX, al
        ret

; cue_tick: with /C:n, ReBeep's last rule to fire read. While the song plays, a flagged key
; stops it; otherwise a change to the cue's rule plays it. Clobbers everything but BP.
cue_tick:
        cmp     byte [cue], 0
        je      .ret
        les     si, [prof_ptr]
        mov     al, [es:si + PT_STATE]
        mov     ah, [last_state]
        mov     [last_state], al
        test    byte [st_flags], STF_PLAYING
        jz      .waiting
        cmp     byte [key_hit], 0
        je      .ret
        or      byte [st_flags], STF_KEY
        jmp     halt
.waiting:
        cmp     al, ah
        je      .ret
        cmp     al, [cue]
        jne     .ret
        mov     byte [key_hit], 0
        inc     dword [st_cues]
        xor     bl, bl                  ; ReBeep owns 105h and 01h
        jmp     play                    ; a failed move sets STF_XMS, and nothing plays
.ret:
        ret

; play_tick: one 1,024th of a second. Every record now due is written, then the count to the
; next goes down; once every record is written and the song's length is reached, it ends.
play_tick:
        cmp     dword [left], 0
        je      .counted
.due:
        cmp     word [due_in], 0
        jne     .later
        call    write_head
        jc      .failed
        cmp     dword [left], 0
        jne     .due
        jmp     .counted
.later:
        dec     word [due_in]
.counted:
        inc     dword [st_elapsed]
        cmp     dword [left], 0
        jne     .ret
        mov     ax, [st_elapsed + 2]
        cmp     ax, [st_length + 2]
        jb      .ret
        ja      .end
        mov     ax, [st_elapsed]
        cmp     ax, [st_length]
        jb      .ret
.end:
        or      byte [st_flags], STF_ENDED
        jmp     halt
.failed:
        or      byte [st_flags], STF_XMS
        jmp     halt
.ret:
        ret

; write_head: the record at pos written, then the next made the head, its delay in due_in.
; Leaving a half of the buffer refills that half. Out: CF set when the move failed.
write_head:
        mov     si, [pos]
        mov     bl, [buffer + si + 2]
        mov     bh, [buffer + si + 1]
        shr     bh, 7                   ; the bank: the delay word's bit 15
        mov     al, [buffer + si + 3]
        call    opl_put
        sub     dword [left], 1
        add     si, REC_SIZE
        xor     di, di
        cmp     si, HALF_BYTES
        je      .refill
        mov     di, HALF_BYTES
        cmp     si, BUF_BYTES
        jne     .head
        xor     si, si
.refill:
        call    refill                  ; DI = the half just left
        jc      .ret
.head:
        mov     [pos], si
        cmp     dword [left], 0
        je      .ok
        mov     ax, [buffer + si]
        and     ah, 7Fh
        mov     [due_in], ax
.ok:
        clc
.ret:
        ret

; refill: up to 256 of the next records moved from XMS into the buffer's half at DI (0 or
; 1,024). Out: CF set when the move failed. Clobbers AX, CX and DX.
refill:
        push    si
        mov     ax, [st_count]
        mov     dx, [st_count + 2]
        sub     ax, [fill]
        sbb     dx, [fill + 2]
        jnz     .whole
        cmp     ax, HALF_RECS
        jbe     .some
.whole:
        mov     ax, HALF_RECS
.some:
        mov     cx, ax
        jcxz    .none
        shl     ax, 2
        mov     [mv_len], ax
        mov     word [mv_len + 2], 0
        mov     ax, [fill]
        mov     dx, [fill + 2]
        add     ax, ax
        adc     dx, dx
        add     ax, ax
        adc     dx, dx
        mov     [mv_src], ax            ; the block's handle is in mv_sh
        mov     [mv_src + 2], dx
        lea     ax, [buffer + di]
        mov     [mv_dst], ax            ; handle 0: segment:offset
        mov     [mv_dst + 2], cs
        add     [fill], cx
        adc     word [fill + 2], 0
        push    bx
        mov     si, move
        mov     ah, 0Bh
        call    far [xms_entry]
        pop     bx
        cmp     ax, 1
        jne     .failed
.none:
        clc
        pop     si
        ret
.failed:
        stc
        pop     si
        ret

; opl_put: BX = register (bit 8 = bank 1), AL = value, written. A B0h-B8h value is kept in
; keys for stop; a key-off is followed by about 25 us of status reads. Clobbers AX.
opl_put:
        call    opl_hw_write
        mov     ah, bl
        sub     ah, REG_KEYBLK
        cmp     ah, 8
        ja      .ret
        push    bx
        test    bh, 1
        mov     bl, ah
        mov     bh, 0
        jz      .bank0
        add     bl, 9
.bank0:
        mov     [keys + bx], al
        pop     bx
        test    al, KEY_ON
        jnz     .ret
        push    cx
        push    dx
        mov     dx, OPL_ADDR1
        mov     cx, KEYOFF_READS
.wait:
        in      al, dx
        loop    .wait
        pop     dx
        pop     cx
.ret:
        ret

; opl_hw_write: BX = register 000h-1FFh (bit 8 = bank 1), AL = value. engine/opl.asm's, with
; the status reads the chip needs after each write.
opl_hw_write:
        push    dx
        push    ax
        mov     dx, OPL_ADDR1
        test    bh, 1
        jz      .bank
        mov     dx, OPL_ADDR2
.bank:
        mov     al, bl
        out     dx, al
        mov     dx, OPL_ADDR1           ; the status port, whichever bank
        mov     ah, [opl_idx_reads]
.idx:
        in      al, dx
        dec     ah
        jnz     .idx
        pop     ax
        push    ax
        inc     dx                      ; the data port of the bank
        test    bh, 1
        jz      .data
        inc     dx
        inc     dx
.data:
        out     dx, al
        mov     dx, OPL_ADDR1
        mov     ah, [opl_data_reads]
.dat:
        in      al, dx
        dec     ah
        jnz     .dat
        pop     ax
        pop     dx
        ret

; play: the song from its start. BL = 1: OPL3 mode and wave select set first, as no ReBeep
; owns them. Out: CF set when the first moves failed and nothing plays.
play:
        push    bx
        call    stop
        pop     bx
        cmp     bl, 1
        jne     .chip
        mov     bx, REG_NEW
        mov     al, 01h
        call    opl_hw_write
        mov     byte [set_new], 1
        mov     bx, REG_TEST
        mov     al, 20h
        call    opl_hw_write
.chip:
        push    cs
        pop     es
        mov     di, keys
        mov     cx, CHANNELS
        xor     al, al
        rep     stosb
        call    bios_ticks
        mov     [st_start], ax
        mov     [st_start + 2], dx
        mov     [st_stop], ax
        mov     [st_stop + 2], dx
        xor     ax, ax
        mov     [pending], ax
        mov     [pos], ax
        mov     dword [st_restarts], 0
        mov     dword [st_late], 0
        mov     dword [st_elapsed], 0
        mov     dword [fill], 0
        mov     ax, [st_count]
        mov     [left], ax
        mov     ax, [st_count + 2]
        mov     [left + 2], ax
        and     byte [st_flags], ~(STF_ENDED | STF_XMS | STF_KEY)
        or      byte [st_flags], STF_PLAYED
        xor     di, di
        call    refill
        jc      .failed
        mov     di, HALF_BYTES
        call    refill
        jc      .failed
        mov     ax, [buffer]
        and     ah, 7Fh
        mov     [due_in], ax
        or      byte [st_flags], STF_PLAYING
        cmp     byte [cue], 0
        jne     .clocked                ; with /C:n the clock runs from load to unload
        call    clock_on
.clocked:
        clc
        ret
.failed:
        or      byte [st_flags], STF_XMS
        stc
        ret

; stop: halt, when it plays.
stop:
        test    byte [st_flags], STF_PLAYING
        jz      .ret
        jmp     halt
.ret:
        ret

; halt: the clock let go (kept with /C:n), every channel keyed on keyed off, and the stop
; time kept.
halt:
        and     byte [st_flags], ~STF_PLAYING
        cmp     byte [cue], 0
        jne     .held
        call    clock_off
.held:
        call    keys_off
        call    bios_ticks
        mov     [st_stop], ax
        mov     [st_stop + 2], dx
        ret

; keys_off: each channel whose last B0h write keyed it on, written again with the key clear.
keys_off:
        xor     si, si
.next:
        mov     al, [keys + si]
        test    al, KEY_ON
        jz      .skip
        and     al, ~KEY_ON
        mov     bx, si
        cmp     bx, 9
        jb      .bank0
        add     bx, 100h - 9
.bank0:
        add     bx, REG_KEYBLK
        call    opl_put
.skip:
        inc     si
        cmp     si, CHANNELS
        jb      .next
        ret

; clock_on: the periodic interrupt at 1,024 Hz, and IRQ 8 and its cascade unmasked. Register
; C is read first, so a flag left from before can't hold the line.
clock_on:
        mov     al, RTC_NMI_OFF | RTC_A
        out     RTC_INDEX, al
        in      al, RTC_DATA
        mov     [saved_a], al
        and     al, 0F0h
        or      al, RTC_RATE
        mov     ah, al
        mov     al, RTC_NMI_OFF | RTC_A
        out     RTC_INDEX, al
        mov     al, ah
        out     RTC_DATA, al
        mov     al, RTC_NMI_OFF | RTC_C
        out     RTC_INDEX, al
        in      al, RTC_DATA
        mov     al, RTC_NMI_OFF | RTC_B
        out     RTC_INDEX, al
        in      al, RTC_DATA
        or      al, RTC_PIE
        mov     ah, al
        mov     al, RTC_NMI_OFF | RTC_B
        out     RTC_INDEX, al
        mov     al, ah
        out     RTC_DATA, al
        mov     al, RTC_D
        out     RTC_INDEX, al
        in      al, PIC2_MASK
        mov     ah, al
        and     ah, 01h
        mov     [saved_mask8], ah
        and     al, 0FEh
        out     PIC2_MASK, al
        in      al, PIC1_MASK
        and     al, 0FBh
        out     PIC1_MASK, al
        ret

; clock_off: register A's rate given back; the periodic interrupt off and IRQ 8's mask as it
; was, unless an INT 15h wait is using them.
clock_off:
        mov     al, RTC_NMI_OFF | RTC_A
        out     RTC_INDEX, al
        mov     al, [saved_a]
        and     al, 7Fh                 ; bit 7 is read-only
        out     RTC_DATA, al
        push    es
        mov     ax, BDA
        mov     es, ax
        test    byte [es:BDA_RTC_WAIT], 01h
        pop     es
        jnz     .done
        mov     al, RTC_NMI_OFF | RTC_B
        out     RTC_INDEX, al
        in      al, RTC_DATA
        and     al, ~RTC_PIE
        mov     ah, al
        mov     al, RTC_NMI_OFF | RTC_B
        out     RTC_INDEX, al
        mov     al, ah
        out     RTC_DATA, al
        in      al, PIC2_MASK
        and     al, 0FEh
        or      al, [saved_mask8]
        out     PIC2_MASK, al
.done:
        mov     al, RTC_D
        out     RTC_INDEX, al
        ret

; bios_ticks: DX:AX = the BIOS's tick count, read with interrupts off.
bios_ticks:
        push    es
        mov     ax, BDA
        mov     es, ax
        mov     ax, [es:BDA_TICKS]
        mov     dx, [es:BDA_TICKS + 2]
        pop     es
        ret

; uninstall: INT 2Dh and INT 70h (and INT 09h and the clock, with /C:n) given back and the
; song's extended memory freed. Out: CF set, nothing changed, when a vector no longer points here.
uninstall:
        xor     ax, ax
        mov     es, ax
        mov     ax, cs
        cmp     [es:70h * 4 + 2], ax
        jne     .refuse
        cmp     word [es:70h * 4], rtc_isr
        jne     .refuse
        cmp     [es:2Dh * 4 + 2], ax
        jne     .refuse
        cmp     word [es:2Dh * 4], amis_isr
        jne     .refuse
        cmp     byte [cue], 0
        je      .checked
        cmp     [es:09h * 4 + 2], ax
        jne     .refuse
        cmp     word [es:09h * 4], kbd_isr
        jne     .refuse
        mov     ax, [old09]
        mov     [es:09h * 4], ax
        mov     ax, [old09 + 2]
        mov     [es:09h * 4 + 2], ax
        mov     byte [cue], 0
        call    clock_off
.checked:
        mov     ax, [old70]
        mov     [es:70h * 4], ax
        mov     ax, [old70 + 2]
        mov     [es:70h * 4 + 2], ax
        mov     ax, [old2d]
        mov     [es:2Dh * 4], ax
        mov     ax, [old2d + 2]
        mov     [es:2Dh * 4 + 2], ax
        cmp     byte [set_new], 0       ; OPL3 mode left, as ReBeep's unload does: in it an
        je      .mode                   ; OPL2 program's channels are silent (no C0h output bits)
        mov     bx, REG_NEW
        xor     al, al
        call    opl_hw_write
.mode:
        mov     dx, [xms_handle]
        mov     ah, 0Ah
        call    far [xms_entry]
        clc
        ret
.refuse:
        stc
        ret

amis_id         db      0
old2d           dd      0
old70           dd      0
old09           dd      0
prof_ptr        dd      0               ; ReBeep's profile table, offset then segment (/C:n)
cue             db      0               ; the cue's rule as PT_STATE holds it, (n + 1) * 2; 0: none
last_state      db      0               ; PT_STATE at the tick before
key_hit         db      0               ; kbd_isr saw a key while the song played
xms_entry       dd      0
xms_handle      dw      0
psp             dw      0
opl_idx_reads   db      OPL2_IDX_READS  ; the slow chip's until opl_detect knows
opl_data_reads  db      OPL2_DATA_READS
busy            db      0
set_new         db      0               ; 1: /P switched OPL3 mode on, so unload switches it off
saved_a         db      26h
saved_mask8     db      0
pending         dw      0
saved_ss        dw      0
saved_sp        dw      0
pos             dw      0               ; the head's offset in buffer
due_in          dw      0               ; ticks until the head is due
left            dd      0               ; records not yet written
fill            dd      0               ; the next record to move from XMS
keys            times CHANNELS db 0     ; the last B0h-B8h value, bank 0 then bank 1

; The XMS move (function 0Bh). Handle 0 means conventional memory, offset then segment.
move:
mv_len          dd      0
mv_sh           dw      0
mv_src          dd      0
mv_dh           dw      0
mv_dst          dd      0

; The stats block, function 10h's. Layout version 2.
stats:
st_version      db      2
st_flags        db      0               ; STF_*
st_restarts     dd      0               ; the periodic interrupt switched back on, this play
st_late         dd      0               ; ticks caught up after the one before ran long
st_length       dd      0               ; the song's length, in 1,024ths of a second
st_count        dd      0               ; its records
st_start        dd      0               ; the BIOS's tick count at /P
st_stop         dd      0               ; and at the end or a stop
st_elapsed      dd      0               ; the clock's ticks while it played
st_cues         dd      0               ; plays the cue started (/C:n)
st_rule         db      0FFh            ; the cue's rule, or 0FFh: no /C:

ST_FLAGS        equ     st_flags - stats
ST_RESTARTS     equ     st_restarts - stats
ST_LATE         equ     st_late - stats
ST_LENGTH       equ     st_length - stats
ST_COUNT        equ     st_count - stats
ST_START        equ     st_start - stats
ST_STOP         equ     st_stop - stats
ST_ELAPSED      equ     st_elapsed - stats
ST_CUES         equ     st_cues - stats
ST_RULE         equ     st_rule - stats

ident           db      "MetalHex", "RBPLAYER"
                db      "RBPLAYER, a .RBW write-list player", 0
hooks           db      70h
                dw      rtc_isr
                db      2Dh
                dw      amis_isr
hooks_cue       db      70h
                dw      rtc_isr
                db      09h
                dw      kbd_isr
                db      2Dh
                dw      amis_isr

                align   2
buffer          times BUF_BYTES db 0
                times STACK_BYTES db 0
stack_top:

resident_end:

; ---------------------------------------------------------------- startup, freed

RESIDENT_PARAS  equ     (resident_end - image_start + 100h + 15) >> 4

EXIT_OK         equ     0
EXIT_FAILED     equ     1
EXIT_USAGE      equ     2
PATH_MAX        equ     127

%macro DIE 2                            ; print the message at %1, exit with code %2
        mov     dx, %1
        mov     al, %2
        jmp     die
%endmacro

startup:
        cld
        call    parse
        jnc     .parsed
        DIE     msg_usage, EXIT_USAGE
.parsed:
        cmp     byte [mode], '?'
        jne     .find
        DIE     msg_usage, EXIT_OK
.find:
        mov     si, ident
        call    amis_find
        jc      .absent
        mov     [res_id], al
        mov     [res_seg], dx
        cmp     byte [mode], 'L'
        jne     command
        DIE     msg_already, EXIT_FAILED
.absent:
        cmp     byte [mode], 'L'
        je      load
        DIE     msg_notloaded, EXIT_FAILED

; ---------------------------------------------------------------- load

load:
        call    opl_detect
        cmp     al, 3
        je      .opl3
        DIE     msg_noopl3, EXIT_FAILED
.opl3:
        cmp     byte [free_ok], 0
        jne     .slot
        DIE     msg_noslot, EXIT_FAILED
.slot:
        mov     al, [free_id]
        mov     [amis_id], al           ; before find_profile: its search moves free_id
        cmp     byte [cue_rule], 0FFh
        je      .uncued
        call    find_profile
        jnc     .uncued
        mov     al, EXIT_FAILED
        jmp     die
.uncued:
        mov     ax, 4300h
        int     2Fh
        cmp     al, 80h
        je      .xms
        DIE     msg_noxms, EXIT_FAILED
.xms:
        mov     ax, 4310h
        int     2Fh
        mov     [xms_entry], bx
        mov     [xms_entry + 2], es
        push    cs
        pop     es
        call    read_song
        jnc     .read
        mov     al, EXIT_FAILED
        jmp     die
.read:
        mov     ax, 3570h
        int     21h
        mov     [old70], bx
        mov     [old70 + 2], es
        mov     ax, 352Dh
        int     21h
        mov     [old2d], bx
        mov     [old2d + 2], es
        push    cs
        pop     es
        mov     [psp], cs
        mov     dx, rtc_isr
        mov     ax, 2570h
        int     21h
        mov     dx, amis_isr
        mov     ax, 252Dh
        int     21h
        cmp     byte [cue], 0
        je      .hooked
        mov     ax, 3509h
        int     21h
        mov     [old09], bx
        mov     [old09 + 2], es
        push    cs
        pop     es
        mov     dx, kbd_isr
        mov     ax, 2509h
        int     21h
        pushf
        cli
        les     si, [prof_ptr]          ; a rule that already fired starts nothing
        mov     al, [es:si + PT_STATE]
        mov     [last_state], al
        push    cs
        pop     es
        call    clock_on
        popf
.hooked:
        call    print_loaded
        mov     es, [2Ch]               ; the environment isn't needed once resident
        mov     ah, 49h
        int     21h
        jc      .env
        mov     word [2Ch], 0
.env:
        xor     bx, bx                  ; a resident copy must not keep a redirected output open
.close:
        mov     ah, 3Eh
        int     21h
        inc     bx
        cmp     bx, 5
        jb      .close
        mov     dx, RESIDENT_PARAS
        mov     ax, 3100h
        int     21h

; read_song: the file at path checked and copied into a new XMS block, through the buffer.
; Out: CF clear with st_count, st_length, xms_handle and the move's handles set; or CF set,
; DX = the message, the file closed and the block freed.
read_song:
        mov     dx, path
        mov     ax, 3D00h
        int     21h
        jnc     .open
        mov     dx, msg_open
        stc
        ret
.open:
        mov     [file], ax
        mov     bx, ax
        mov     ax, 4202h
        xor     cx, cx
        xor     dx, dx
        int     21h
        jc      .bad_read
        mov     [fsize], ax
        mov     [fsize + 2], dx
        mov     ax, 4200h
        xor     cx, cx
        xor     dx, dx
        int     21h
        jc      .bad_read
        mov     dx, header
        mov     cx, RBW_HEADER
        mov     ah, 3Fh
        int     21h
        jc      .bad_read
        cmp     ax, RBW_HEADER
        jne     .bad_file
        cmp     dword [header], RBW_MAGIC
        jne     .bad_file
        cmp     word [header + 4], RBW_VERSION
        jne     .bad_version
        cmp     word [header + 6], RBW_HEADER
        jne     .bad_file
        mov     eax, [header + 12]
        or      eax, eax
        jz      .bad_file
        cmp     eax, 1000000h           ; 64 MB of records: far past anything real
        jae     .bad_file
        shl     eax, 2
        mov     [bytes], eax
        add     eax, RBW_HEADER
        cmp     eax, [fsize]
        jne     .bad_file
        mov     eax, [header + 12]
        mov     [st_count], eax
        mov     eax, [header + 8]
        mov     [st_length], eax
        mov     eax, [bytes]
        add     eax, 1023
        shr     eax, 10
        mov     [kb], ax
        mov     dx, ax
        mov     ah, 09h
        call    far [xms_entry]
        cmp     ax, 1
        je      .block
        mov     dx, msg_xmsfull
        jmp     .fail
.block:
        mov     [xms_handle], dx
        mov     word [mv_sh], 0         ; from the buffer, segment:offset
        mov     word [mv_src], buffer
        mov     [mv_src + 2], cs
        mov     [mv_dh], dx
        mov     dword [mv_dst], 0
.chunk:
        mov     eax, [bytes]
        sub     eax, [mv_dst]
        jz      .copied
        cmp     eax, BUF_BYTES
        jbe     .some
        mov     eax, BUF_BYTES
.some:
        mov     [mv_len], eax
        mov     cx, ax
        mov     bx, [file]
        mov     dx, buffer
        mov     ah, 3Fh
        int     21h
        jc      .bad_read
        cmp     ax, cx
        jne     .bad_read
        mov     si, move
        mov     ah, 0Bh
        call    far [xms_entry]
        cmp     ax, 1
        jne     .bad_move
        mov     eax, [mv_len]
        add     [mv_dst], eax
        jmp     .chunk
.copied:
        mov     ax, [xms_handle]        ; playing moves from the block to the buffer
        mov     [mv_sh], ax
        mov     word [mv_dh], 0
        mov     bx, [file]
        mov     ah, 3Eh
        int     21h
        clc
        ret
.bad_read:
        mov     dx, msg_read
        jmp     .fail
.bad_file:
        mov     dx, msg_badfile
        jmp     .fail
.bad_version:
        mov     dx, msg_version
        jmp     .fail
.bad_move:
        mov     dx, msg_xmsmove
.fail:
        push    dx
        mov     bx, [file]
        mov     ah, 3Eh
        int     21h
        mov     dx, [xms_handle]
        or      dx, dx
        jz      .unheld
        mov     ah, 0Ah
        call    far [xms_entry]
.unheld:
        pop     dx
        stc
        ret

print_loaded:
        mov     dx, msg_loaded
        call    print
        mov     eax, [st_count]
        call    print_dec
        mov     dx, msg_loaded2
        call    print
        mov     eax, [st_length]
        call    hundredths_1024
        call    print_time
        mov     dx, msg_loaded3
        call    print
        movzx   eax, word [kb]
        call    print_dec
        mov     dx, msg_loaded4
        call    print
        mov     eax, RESIDENT_PARAS * 16
        call    print_dec
        mov     dx, msg_loaded5
        call    print
        cmp     byte [cue], 0
        je      .ret
        mov     dx, msg_cued
        call    print
        movzx   eax, byte [st_rule]
        call    print_dec
        mov     dx, msg_cued2
        jmp     print
.ret:
        ret

; find_profile: ReBeep found, and its profile table checked for the rule /C: names. Out: CF
; clear with prof_ptr, cue and st_rule set; or CF set and DX = the message.
find_profile:
        mov     si, rebeep_sig
        call    amis_find
        jnc     .found
        mov     dx, msg_norebeep
        stc
        ret
.found:
        mov     ah, al
        mov     al, AMIS_FN_PROFILE
        int     2Dh
        push    cs
        pop     ds
        cld
        cmp     al, 0FFh
        jne     .inactive
        mov     es, dx
        cmp     byte [es:bx + PT_LAYOUT], PROF_LAYOUT
        jne     .layout
        cmp     byte [es:bx + PT_ACTIVE], 0
        je      .inactive
        mov     al, [cue_rule]
        cmp     al, [es:bx + PT_COUNT]
        jae     .norule
        mov     [prof_ptr], bx
        mov     [prof_ptr + 2], dx
        mov     [st_rule], al
        inc     al
        shl     al, 1
        mov     [cue], al
        push    cs
        pop     es
        clc
        ret
.inactive:
        mov     dx, msg_noprofile
        jmp     .fail
.layout:
        mov     dx, msg_layout
        jmp     .fail
.norule:
        mov     dx, msg_norule
.fail:
        push    cs
        pop     es
        stc
        ret

; ---------------------------------------------------------------- the commands

command:
        cmp     byte [mode], 'S'
        je      .stop
        cmp     byte [mode], 'U'
        je      .unload
        cmp     byte [mode], 'W'
        je      .wait
        mov     si, rebeep_sig          ; /P: a ReBeep owns 105h and 01h when it is loaded
        call    amis_find
        mov     bl, 0
        jnc     .play
        mov     bl, 1
.play:
        mov     al, FN_PLAY
        call    res_call
        or      al, al
        jnz     .playing
        DIE     msg_xmsmove, EXIT_FAILED
.playing:
        mov     dx, msg_playing
        call    print
        jmp     done
.stop:
        mov     al, FN_STOP
        call    res_call
        mov     dx, msg_stopped
        call    print
        jmp     done
.wait:                                  ; the flags are read where they live, each interrupt
        mov     al, FN_STATE
        call    res_call
        mov     es, [res_seg]
        test    byte [es:bx + ST_FLAGS], STF_PLAYING
        jnz     .waiting
        DIE     msg_notplaying, EXIT_FAILED
.waiting:
        sti
        hlt
        test    byte [es:bx + ST_FLAGS], STF_PLAYING
        jz      .ended
        mov     ah, 01h
        int     16h
        jz      .waiting
        xor     ah, ah                  ; the key is used up, so the next program doesn't get it
        int     16h
        mov     al, FN_STOP
        call    res_call
        mov     dx, msg_keystop
        call    print
        jmp     done
.ended:
        mov     dx, msg_ended
        call    print
        jmp     done
.unload:
        mov     al, FN_STOP
        call    res_call
        mov     al, FN_STATE
        call    res_call
        mov     es, [res_seg]
        call    report
        push    cs
        pop     es
        mov     al, FN_UNINSTALL
        call    res_call
        or      al, al
        jnz     .free
        DIE     msg_refused, EXIT_FAILED
.free:
        mov     es, bx
        mov     ah, 49h
        int     21h
        jnc     .gone
        DIE     msg_doserr, EXIT_FAILED
.gone:
        mov     dx, msg_unloaded
        call    print
done:
        mov     ax, 4C00h | EXIT_OK
        int     21h

; report: ES:BX = the resident stats block, printed.
report:
        mov     dx, msg_song
        call    print
        mov     eax, [es:bx + ST_LENGTH]
        call    hundredths_1024
        call    print_time
        mov     dx, msg_song2
        call    print
        mov     eax, [es:bx + ST_COUNT]
        call    print_dec
        mov     dx, msg_song3
        call    print
        movzx   eax, byte [es:bx + ST_RULE]
        cmp     al, 0FFh
        je      .uncued
        push    eax
        mov     dx, msg_cue
        call    print                   ; DOS 09h returns AL = '$'
        pop     eax
        call    print_dec
        mov     dx, msg_cue2
        call    print
        mov     eax, [es:bx + ST_CUES]
        call    print_dec
        mov     dx, msg_clock3
        call    print
.uncued:
        test    byte [es:bx + ST_FLAGS], STF_PLAYED
        jnz     .played
        mov     dx, msg_unplayed
        jmp     print
.played:
        mov     dx, msg_played
        call    print
        mov     eax, [es:bx + ST_STOP]
        sub     eax, [es:bx + ST_START]
        jnc     .sameday
        add     eax, DAY_TICKS
.sameday:
        mov     ecx, 6553600            ; ticks x 65,536 x 100 / 1,193,182: hundredths
        mul     ecx
        mov     ecx, 1193182
        div     ecx
        call    print_time
        mov     dx, msg_played2
        call    print
        mov     eax, [es:bx + ST_ELAPSED]
        call    hundredths_1024
        call    print_time
        mov     dx, msg_toend
        test    byte [es:bx + ST_FLAGS], STF_ENDED
        jnz     .how
        mov     dx, msg_atkey
        test    byte [es:bx + ST_FLAGS], STF_KEY
        jnz     .how
        mov     dx, msg_early
.how:
        call    print
        test    byte [es:bx + ST_FLAGS], STF_XMS
        jz      .clock
        mov     dx, msg_failed
        call    print
.clock:
        mov     dx, msg_clock
        call    print
        mov     eax, [es:bx + ST_RESTARTS]
        call    print_dec
        mov     dx, msg_clock2
        call    print
        mov     eax, [es:bx + ST_LATE]
        call    print_dec
        mov     dx, msg_clock3
        jmp     print

; res_call: AL = function, on the resident copy. Out: AL, BX as the function returns them.
res_call:
        mov     ah, [res_id]
        int     2Dh
        push    cs
        pop     ds
        cld
        ret

; amis_find: look through the multiplex numbers with function 00h for the 16-byte signature
; at SI. Out: CF clear when found, AL = its number and DX = its segment; CF set when not.
; Either way free_ok is 1 and free_id the lowest unused number, when there is one.
amis_find:
        mov     [sig], si
        mov     byte [free_ok], 0
        mov     ax, 352Dh
        int     21h
        mov     ax, es
        or      ax, bx
        jnz     .scan
        mov     byte [free_ok], 1       ; no INT 2Dh handler at all: any number is free
        mov     byte [free_id], 0
        jmp     .none
.scan:
        mov     byte [scan_id], 0
.try:
        mov     ah, [scan_id]
        xor     al, al
        int     2Dh
        push    cs
        pop     ds
        cld
        or      al, al
        jnz     .used
        cmp     byte [free_ok], 0
        jne     .next
        mov     byte [free_ok], 1
        mov     al, [scan_id]
        mov     [free_id], al
        jmp     .next
.used:
        cmp     al, 0FFh
        jne     .next
        mov     es, dx
        mov     si, [sig]
        mov     cx, 16
        repe    cmpsb
        jne     .next
        mov     al, [scan_id]
        push    cs
        pop     es
        clc
        ret
.next:
        inc     byte [scan_id]
        jnz     .try
.none:
        push    cs
        pop     es
        stc
        ret

; parse: the command line. Out: CF clear and mode = 'L' (with path), 'P', 'W', 'S', 'U' or '?';
; CF set when it isn't one of those.
parse:
        mov     si, 81h
        mov     bl, [80h]
        xor     bh, bh
        mov     byte [si + bx], 0
.skip:
        lodsb
        cmp     al, ' '
        je      .skip
        cmp     al, 9
        je      .skip
        or      al, al
        jz      .bad
        cmp     al, '/'
        je      .option
        mov     di, path
        mov     cx, PATH_MAX
.copy:
        stosb
        lodsb
        cmp     al, ' '
        jbe     .copied
        loop    .copy
        jmp     .bad
.copied:
        mov     byte [di], 0
        mov     byte [mode], 'L'
.loadrest:                              ; blanks, and /C:n once
        or      al, al
        jz      .ok
        cmp     al, ' '
        je      .loadnext
        cmp     al, 9
        je      .loadnext
        cmp     al, '/'
        jne     .bad
        cmp     byte [cue_rule], 0FFh
        jne     .bad
        lodsb
        and     al, 0DFh
        cmp     al, 'C'
        jne     .bad
        lodsb
        cmp     al, ':'
        jne     .bad
        xor     bl, bl                  ; the number
        xor     cx, cx                  ; its digits
.digit:
        lodsb
        cmp     al, '0'
        jb      .number
        cmp     al, '9'
        ja      .number
        sub     al, '0'
        xchg    al, bl
        mov     ah, 10
        mul     ah
        add     bl, al
        inc     cx
        cmp     bl, PROF_RULES - 1
        ja      .bad
        jmp     .digit
.number:
        jcxz    .bad
        mov     [cue_rule], bl
        jmp     .loadrest
.loadnext:
        lodsb
        jmp     .loadrest
.option:
        lodsb
        cmp     al, '?'
        je      .mode
        and     al, 0DFh
        cmp     al, 'P'
        je      .mode
        cmp     al, 'S'
        je      .mode
        cmp     al, 'W'
        je      .mode
        cmp     al, 'U'
        jne     .bad
.mode:
        mov     [mode], al
        lodsb
.rest:                                  ; only blanks may follow
        or      al, al
        jz      .ok
        cmp     al, ' '
        je      .blank
        cmp     al, 9
        jne     .bad
.blank:
        lodsb
        jmp     .rest
.ok:
        clc
        ret
.bad:
        stc
        ret

; hundredths_1024: EAX = 1,024ths of a second, made hundredths.
hundredths_1024:
        mov     ecx, 100
        mul     ecx
        mov     ecx, 1024
        div     ecx
        ret

; print_time: EAX = hundredths of a second, printed as m:ss.cc.
print_time:
        xor     edx, edx
        mov     ecx, 6000
        div     ecx
        push    edx
        call    print_dec
        mov     dl, ':'
        call    putc
        pop     eax
        xor     edx, edx
        mov     ecx, 100
        div     ecx
        push    dx
        call    print_2
        mov     dl, '.'
        call    putc
        pop     ax
print_2:                                ; AL = 0 to 99, as two digits
        aam
        add     ax, '00'
        push    ax
        mov     dl, ah
        call    putc
        pop     ax
        mov     dl, al
        jmp     putc

; print_dec: EAX printed in decimal. Clobbers ECX and EDX.
print_dec:
        push    si
        mov     ecx, 10
        xor     si, si
.divide:
        xor     edx, edx
        div     ecx
        push    dx
        inc     si
        or      eax, eax
        jnz     .divide
.out:
        pop     dx
        add     dl, '0'
        call    putc
        dec     si
        jnz     .out
        pop     si
        ret

putc:
        mov     ah, 02h
        int     21h
        ret

print:
        mov     ah, 09h
        int     21h
        ret

die:
        push    ax
        call    print
        pop     ax
        mov     ah, 4Ch
        int     21h

msg_usage       db      "RBPLAYER: plays a .RBW write list on an OPL3, from XMS. Dev-only.", 13, 10
                db      "  RBPLAYER <file>   load the song and stay resident", 13, 10
                db      "  RBPLAYER <file> /C:n  the same, and it plays when ReBeep's rule n fires,", 13, 10
                db      "                    and a key then stops it", 13, 10
                db      "  RBPLAYER /P       play it from its start", 13, 10
                db      "  RBPLAYER /W       wait until it ends, or stop it at a key", 13, 10
                db      "  RBPLAYER /S       stop", 13, 10
                db      "  RBPLAYER /U       stop, print the play time, and unload", 13, 10, "$"
msg_already     db      "RBPLAYER: already loaded. RBPLAYER /U first.", 13, 10, "$"
msg_notloaded   db      "RBPLAYER: not loaded. Load a song first: RBPLAYER <file>.", 13, 10, "$"
msg_noopl3      db      "RBPLAYER: no OPL3 found.", 13, 10, "$"
msg_noslot      db      "RBPLAYER: no free AMIS multiplex number.", 13, 10, "$"
msg_noxms       db      "RBPLAYER: no XMS driver.", 13, 10, "$"
msg_open        db      "RBPLAYER: can't open the file.", 13, 10, "$"
msg_read        db      "RBPLAYER: can't read the file.", 13, 10, "$"
msg_badfile     db      "RBPLAYER: not a .RBW write list, or its length doesn't match its header.", 13, 10, "$"
msg_version     db      "RBPLAYER: a .RBW version this player doesn't know.", 13, 10, "$"
msg_xmsfull     db      "RBPLAYER: not enough XMS for the song.", 13, 10, "$"
msg_xmsmove     db      "RBPLAYER: an XMS move failed.", 13, 10, "$"
msg_loaded      db      "RBPLAYER: loaded, $"
msg_loaded2     db      " writes, $"
msg_loaded3     db      ", $"
msg_loaded4     db      " KB of XMS, $"
msg_loaded5     db      " bytes resident.", 13, 10, "$"
msg_cued        db      "RBPLAYER: it plays when ReBeep's rule $"
msg_cued2       db      " fires; a key then stops it.", 13, 10, "$"
msg_norebeep    db      "RBPLAYER: /C: needs ReBeep loaded, with a profile.", 13, 10, "$"
msg_noprofile   db      "RBPLAYER: ReBeep has no profile on. Load one first: REBEEP /G:<name>.", 13, 10, "$"
msg_layout      db      "RBPLAYER: ReBeep's profile table has a layout this player doesn't know.", 13, 10, "$"
msg_norule      db      "RBPLAYER: ReBeep's profile has no rule of that number.", 13, 10, "$"
msg_cue         db      "RBPLAYER: plays started by ReBeep's rule $"
msg_cue2        db      ": $"
msg_atkey       db      " by its own, stopped at a key.", 13, 10, "$"
msg_playing     db      "RBPLAYER: playing.", 13, 10, "$"
msg_stopped     db      "RBPLAYER: stopped.", 13, 10, "$"
msg_notplaying  db      "RBPLAYER: not playing.", 13, 10, "$"
msg_ended       db      "RBPLAYER: the song ended.", 13, 10, "$"
msg_keystop     db      "RBPLAYER: stopped at a key.", 13, 10, "$"
msg_song        db      "RBPLAYER: the song is $"
msg_song2       db      " long, $"
msg_song3       db      " writes.", 13, 10, "$"
msg_unplayed    db      "RBPLAYER: it wasn't played.", 13, 10, "$"
msg_played      db      "RBPLAYER: played $"
msg_played2     db      " by the BIOS clock, $"
msg_toend       db      " by its own, to its end.", 13, 10, "$"
msg_early       db      " by its own, stopped early.", 13, 10, "$"
msg_failed      db      "RBPLAYER: an XMS move failed while it played, so it stopped.", 13, 10, "$"
msg_clock       db      "RBPLAYER: clock restarts $"
msg_clock2      db      ", late ticks $"
msg_clock3      db      ".", 13, 10, "$"
msg_refused     db      "RBPLAYER: can't unload: another program hooked one of its interrupts after it.", 13, 10, "$"
msg_doserr      db      "RBPLAYER: DOS refused to free its memory.", 13, 10, "$"
msg_unloaded    db      "RBPLAYER: unloaded.", 13, 10, "$"

rebeep_sig      db      "MetalHex", "REBEEP  "

mode            db      0
cue_rule        db      0FFh            ; /C:n's n, or 0FFh
res_id          db      0
res_seg         dw      0
free_ok         db      0
free_id         db      0
scan_id         db      0
sig             dw      0
file            dw      0
fsize           dd      0
bytes           dd      0
kb              dw      0
header          times RBW_HEADER db 0
path            times PATH_MAX + 1 db 0

; opl_detect, as ReBeep's startup uses it. It sets cpu 8086 for what follows: keep it last.
%include "startup/opldet.asm"
