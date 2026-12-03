; scrdump - write the text screen to standard output
;
;   scrdump >FILE
;
; Test helper, from head16.  What a program writes to the console cannot
; be redirected, so the console tests clear the screen, run cat, and
; then run this: it writes the 25 rows of the 80-column screen, each
; without its trailing blanks and followed by CR LF.  The characters are
; read through the BIOS (INT 10h 08h), and the cursor is put back.
;
; Build: nasm -f bin -o scrdump.com scrdump.asm

        cpu     8086
        org     100h

start:
        cld
        mov     ah, 0Fh                 ; BH = the active page
        int     10h
        mov     ah, 03h                 ; DX = the cursor
        int     10h
        push    dx

        xor     dx, dx                  ; DH = row, DL = column
row_l:  mov     di, line
        xor     dl, dl
col_l:  mov     ah, 02h                 ; move the cursor
        int     10h
        mov     ah, 08h                 ; AL = the character there
        int     10h
        or      al, al
        jnz     store
        mov     al, ' '
store:  stosb
        inc     dl
        cmp     dl, 80
        jb      col_l

trim:   cmp     di, line
        je      trimmed
        cmp     byte [di - 1], ' '
        jne     trimmed
        dec     di
        jmp     trim
trimmed:
        mov     ax, 0A0Dh               ; CR, LF
        stosw
        push    dx
        push    bx
        mov     dx, line
        mov     cx, di
        sub     cx, dx
        mov     bx, 1
        mov     ah, 40h
        int     21h
        pop     bx
        pop     dx
        inc     dh
        cmp     dh, 25
        jb      row_l

        pop     dx
        mov     ah, 02h
        int     10h
        mov     ax, 4C00h
        int     21h

line:   times   82 db 0
