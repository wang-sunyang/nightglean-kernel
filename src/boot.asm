; ============================================================
;  nightglean kernel - 第一行代码
;
;  这是 CPU 加电后执行的第一段我们自己的代码。
;  BIOS 会把磁盘的第一个扇区（512 字节）加载到内存 0x7C00，
;  然后跳到这里开始执行。
;
;  目标：在屏幕上打印 nightglean 的宣言。
; ============================================================

org 0x7C00          ; 引导扇区被加载到内存的 0x7C00 地址
bits 16             ; CPU 加电时处于 16 位实模式

start:
    ; --- 初始化段寄存器 ---
    xor ax, ax          ; ax = 0
    mov ds, ax          ; 数据段 = 0
    mov es, ax          ; 附加段 = 0
    mov ss, ax          ; 栈段 = 0
    mov sp, 0x7C00      ; 栈顶设在引导代码下方，向下增长

    ; --- 清屏：int 0x10, AH=0x06 滚屏 ---
    mov ah, 0x06
    mov al, 0x00        ; 清空整屏
    mov bh, 0x07        ; 属性：黑底白字
    mov cx, 0x0000      ; 左上角 (0,0)
    mov dx, 0x184F      ; 右下角 (79,24)
    int 0x10

    ; --- 移动光标到 (6, 20) ---
    mov ah, 0x02
    mov bh, 0x00
    mov dh, 6
    mov dl, 20
    int 0x10

    ; --- 打印宣言字符串 ---
    mov si, msg
    call print_string

    ; --- 停机：任务完成，挂在这里 ---
hang:
    hlt
    jmp hang

; ------------------------------------------------------------
;  子程序：打印以 0 结尾的字符串
;  输入：SI = 字符串地址
;  使用 BIOS 电传打字功能 int 0x10, AH=0x0E
; ------------------------------------------------------------
print_string:
    lodsb               ; 把 [SI] 加载到 AL，SI 自动 +1
    test al, al         ; 遇到 0 结束
    jz .done
    mov ah, 0x0E        ; 电传打字模式
    mov bh, 0x00
    mov bl, 0x0A        ; 黑底亮绿字
    int 0x10
    jmp print_string
.done:
    ret

; --- 要显示的内容 ---
msg db "  nightglean kernel", 13, 10
    db "  Build 001 - the first line of code.", 13, 10
    db "  2026, redefining operating systems.", 13, 10
    db 0

; --- 填充到 510 字节，最后 2 字节是引导签名 ---
times 510-($-$$) db 0
dw 0xAA55               ; 引导标志：BIOS 靠它识别这是可启动扇区
