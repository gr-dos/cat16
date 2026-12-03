; fakecon - run a program whose standard output claims to be a device
;
;   fakecon MODE PROGRAM.EXT [ARGUMENTS] >FILE
;
; Test helper, findfail.asm with another INT 21h hook.  While PROGRAM
; runs, "get device information" (INT 21h 4400h) on handle 1 answers as
; the device MODE names, whatever handle 1 really is, so that the bytes
; PROGRAM writes for that device land in FILE and can be compared:
;
;   C  the console, CON: 80D3h (character device, console output bit 1)
;   N  NUL: 8084h
;   A  AUX: 80C0h
;   I  a device that is only the console input: 8081h
;
; With C, writes to handle 1 (INT 21h 40h) also stop at a Ctrl+Z, as
; some DOS console drivers' do (DOSBox-X's does not): DOS writes the bytes before it and
; returns their count.  Standard error is left alone.  The rest of the
; command tail, starting with the blank before ARGUMENTS, is passed to
; PROGRAM unchanged.  The exit status is PROGRAM's, or 255 if it could
; not be run or MODE is not one of the above.
;
; Build: nasm -f bin -o fakecon.com fakecon.asm

        cpu     8086
        org     100h

start:
        mov     sp, stack_top

        ; a .COM program owns all free memory; give back what we do not
        ; use so that there is room to run PROGRAM
        mov     bx, stack_top + 15
        mov     cl, 4
        shr     bx, cl                  ; paragraphs from the PSP
        mov     ah, 4Ah                 ; resize memory block (ES = PSP)
        int     21h
        jc      fail

        jmp     args
bad:    jmp     fail                    ; (for short jumps)
args:   mov     si, 81h
        mov     cl, [80h]
        xor     ch, ch

        ; MODE: one letter, then a blank
        call    skip
        jcxz    bad
        lodsb
        dec     cx
        and     al, 0DFh                ; upper case
        mov     di, modes
.mode:  cmp     byte [di], 0
        je      fail
        cmp     al, [di]
        je      .moded
        add     di, 3
        jmp     .mode
.moded: mov     ax, [di + 1]
        mov     [devword], ax
        cmp     byte [di], 'C'
        jne     .notcon
        mov     byte [zstop], 1
.notcon:
        ; PROGRAM is the next blank-delimited word
        call    skip
        jcxz    bad
        mov     di, progname
.name:  jcxz    .named
        lodsb
        cmp     al, ' '
        je      .blank
        cmp     al, 9
        je      .blank
        stosb
        dec     cx
        jmp     .name
.blank: dec     si
.named: mov     byte [di], 0

        ; the rest of the tail, CR-terminated, is PROGRAM's tail
        mov     di, tail
        mov     al, cl
        stosb
        rep     movsb
        mov     al, 0Dh
        stosb

        ; hook INT 21h for PROGRAM
        mov     ax, 3521h
        int     21h
        mov     [old21], bx
        mov     [old21 + 2], es
        push    cs                      ; EXEC needs ES = CS again
        pop     es
        mov     dx, int21
        mov     ax, 2521h
        int     21h

        mov     [pb_tail + 2], cs
        mov     [pb_fcb1 + 2], cs
        mov     [pb_fcb2 + 2], cs
        mov     [save_sp], sp
        mov     dx, progname
        mov     bx, pblock
        mov     ax, 4B00h               ; load and execute
        int     21h

        ; DOS 2.x keeps only CS:IP across EXEC
        cli
        mov     ax, cs
        mov     ss, ax
        mov     sp, [cs:save_sp]
        sti
        mov     ds, ax
        mov     es, ax
        pushf
        push    ds
        lds     dx, [old21]             ; unhook (flags kept for jc)
        mov     ax, 2521h
        int     21h
        pop     ds
        popf
        jc      fail

        mov     ah, 4Dh                 ; AL = PROGRAM's exit status
        int     21h
        mov     ah, 4Ch
        int     21h

fail:   mov     ax, 4CFFh
        int     21h

; skip: advance SI past blanks, CX the bytes left
skip:   jcxz    .x
        cmp     byte [si], ' '
        je      .s
        cmp     byte [si], 9
        jne     .x
.s:     inc     si
        dec     cx
        jmp     skip
.x:     ret

; INT 21h while PROGRAM runs
int21:  cmp     bx, 1
        jne     .chain
        cmp     ax, 4400h
        je      .info
        cmp     ah, 40h
        jne     .chain
        cmp     byte [cs:zstop], 0
        jne     .write
.chain: jmp     far [cs:old21]

.info:  mov     dx, [cs:devword]
        mov     ax, dx
        jmp     .ok

        ; a console write: only the bytes before a Ctrl+Z
.write: mov     [cs:save_cx], cx
        jcxz    .call
        push    ax
        push    di
        push    es
        push    ds
        pop     es
        mov     di, dx
        mov     al, 1Ah
        cld
        repne   scasb
        jne     .whole
        mov     cx, di
        sub     cx, dx
        dec     cx                      ; the bytes before the Ctrl+Z
        jmp     .counted
.whole: mov     cx, [cs:save_cx]
.counted:
        pop     es
        pop     di
        pop     ax
        jcxz    .none                   ; (a 0-byte write truncates)
.call:  pushf
        call    far [cs:old21]
        mov     cx, [cs:save_cx]
        jc      .err
        jmp     .ok
.none:  mov     cx, [cs:save_cx]
        xor     ax, ax
.ok:    push    bp
        mov     bp, sp
        and     word [bp + 6], 0FFFEh   ; no carry in the caller's flags
        pop     bp
        iret
.err:   push    bp
        mov     bp, sp
        or      word [bp + 6], 1        ; carry in the caller's flags
        pop     bp
        iret

modes:   db     'C'
         dw     80D3h
         db     'N'
         dw     8084h
         db     'A'
         dw     80C0h
         db     'I'
         dw     8081h
         db     0
zstop:   db     0
devword: dw     0
save_cx: dw     0
old21:   dd     0
pblock:  dw     0                       ; inherit the environment
pb_tail: dw     tail, 0
pb_fcb1: dw     5Ch, 0
pb_fcb2: dw     6Ch, 0

        section .bss
save_sp:  resw  1
progname: resb  128
tail:     resb  128
        resb    256
stack_top:
