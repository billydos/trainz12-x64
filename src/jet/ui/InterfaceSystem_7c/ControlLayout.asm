; VC8 placed the virtual ReferenceCount eight bytes later for these four complete controls
; but not for their descendants (Check and Radio are smaller than Switch). Padding the C++
; fields would move every derived member. Keep the compiler's subobject constructors and
; primary RTTI, and supply just the Win32 complete-object tails and their adjusting entries.
.386
.model flat
option casemap:none

extern ??1ReferenceCount@Jet@@MAE@XZ:proc
extern ?DeleteThis@PluginInstance@Jet@@MBAXXZ:proc
extern ?Delete@Alloc@Jet@@SAXPAX@Z:proc

control macro kind, refOffset
    local locator, releaseRef, deleting, subobject, destroyOne, vector, freeBlock, done
    extern ??0&kind&@UI@Jet@@QAE@XZ:proc
    extern ??1&kind&@UI@Jet@@UAE@XZ:proc
    extern ??_R0?AV&kind&@UI@Jet@@@8:byte
    extern ??_R3&kind&@UI@Jet@@8:byte
    public _Ui&kind&Construct, ?Ui&kind&Vb@Jet@@3PAHA, ?Ui&kind&Refs@Jet@@3PAHA, ?Ui&kind&Construct@Jet@@YAXXZ, ?Ui&kind&Destruct@Jet@@YAXXZ, ?Ui&kind&Complete@Jet@@YAXXZ
    .const
    align 4
?Ui&kind&Vb@Jet@@3PAHA label byte
_Ui&kind&Vb dd 0, refOffset - 2ch
locator dd 0, refOffset, 4, offset ??_R0?AV&kind&@UI@Jet@@@8, offset ??_R3&kind&@UI@Jet@@8
    dd offset locator
?Ui&kind&Refs@Jet@@3PAHA label byte
_Ui&kind&Refs dd offset releaseRef, offset deleting
    .code
?Ui&kind&Construct@Jet@@YAXXZ label near
_Ui&kind&Construct proc
    cmp dword ptr [esp+4], 0
    je subobject
    mov dword ptr [ecx+2ch], offset _Ui&kind&Vb
    mov dword ptr [ecx+refOffset+4], 1
subobject:
    push 0
    call ??0&kind&@UI@Jet@@QAE@XZ
    mov edx, [eax+2ch]
    mov edx, [edx+4]
    lea ecx, [edx+eax+2ch]
    mov dword ptr [ecx], offset _Ui&kind&Refs
    sub dword ptr [ecx-4], 8
    ret 4
_Ui&kind&Construct endp

?Ui&kind&Destruct@Jet@@YAXXZ label near
_Ui&kind&Destruct proc
    sub ecx, 8
    jmp ??1&kind&@UI@Jet@@UAE@XZ
_Ui&kind&Destruct endp

?Ui&kind&Complete@Jet@@YAXXZ label near
_Ui&kind&Complete proc
    add ecx, refOffset
    push ecx
    call _Ui&kind&Destruct
    pop ecx
    jmp ??1ReferenceCount@Jet@@MAE@XZ
_Ui&kind&Complete endp

releaseRef:
    mov ecx, [esp+4]
    sub ecx, [ecx-4]
    sub ecx, refOffset - 38h
    mov [esp+4], ecx
    jmp ?DeleteThis@PluginInstance@Jet@@MBAXXZ

deleting:
    sub ecx, [ecx-4]
    sub ecx, refOffset
    push esi
    push edi
    mov esi, ecx
    test byte ptr [esp+12], 2
    jnz vector
    call _Ui&kind&Complete
    jmp freeBlock
vector:
    sub esi, 4
    mov edi, [esi]
destroyOne:
    test edi, edi
    jz freeBlock
    dec edi
    imul ecx, edi, refOffset + 8
    lea ecx, [esi+ecx+4]
    call _Ui&kind&Complete
    jmp destroyOne
freeBlock:
    test byte ptr [esp+12], 1
    jz done
    push esi
    call ?Delete@Alloc@Jet@@SAXPAX@Z
    add esp, 4
done:
    mov eax, esi
    pop edi
    pop esi
    ret 4
endm

control EditBox, 158h
control Static, 15ch
control Button, 184h
control Switch, 1f8h
end
