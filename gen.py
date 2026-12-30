#!/usr/bin/env python3
"""Generates cpu_ops.h: one nested if/else chain with a branch per opcode."""

# action -> { addressing mode: opcode }
T = {
 'LDA': {'imm':0xA9,'zp':0xA5,'zpx':0xB5,'abs':0xAD,'abx':0xBD,'aby':0xB9,'indx':0xA1,'indy':0xB1},
 'LDX': {'imm':0xA2,'zp':0xA6,'zpy':0xB6,'abs':0xAE,'aby':0xBE},
 'LDY': {'imm':0xA0,'zp':0xA4,'zpx':0xB4,'abs':0xAC,'abx':0xBC},
 'STA': {'zp':0x85,'zpx':0x95,'abs':0x8D,'abx':0x9D,'aby':0x99,'indx':0x81,'indy':0x91},
 'STX': {'zp':0x86,'zpy':0x96,'abs':0x8E},
 'STY': {'zp':0x84,'zpx':0x94,'abs':0x8C},
 'ORA': {'imm':0x09,'zp':0x05,'zpx':0x15,'abs':0x0D,'abx':0x1D,'aby':0x19,'indx':0x01,'indy':0x11},
 'AND': {'imm':0x29,'zp':0x25,'zpx':0x35,'abs':0x2D,'abx':0x3D,'aby':0x39,'indx':0x21,'indy':0x31},
 'EOR': {'imm':0x49,'zp':0x45,'zpx':0x55,'abs':0x4D,'abx':0x5D,'aby':0x59,'indx':0x41,'indy':0x51},
 'ADC': {'imm':0x69,'zp':0x65,'zpx':0x75,'abs':0x6D,'abx':0x7D,'aby':0x79,'indx':0x61,'indy':0x71},
 'SBC': {'imm':0xE9,'zp':0xE5,'zpx':0xF5,'abs':0xED,'abx':0xFD,'aby':0xF9,'indx':0xE1,'indy':0xF1},
 'CMP': {'imm':0xC9,'zp':0xC5,'zpx':0xD5,'abs':0xCD,'abx':0xDD,'aby':0xD9,'indx':0xC1,'indy':0xD1},
 'CPX': {'imm':0xE0,'zp':0xE4,'abs':0xEC},
 'CPY': {'imm':0xC0,'zp':0xC4,'abs':0xCC},
 'BIT': {'zp':0x24,'abs':0x2C},
 'INC': {'zp':0xE6,'zpx':0xF6,'abs':0xEE,'abx':0xFE},
 'DEC': {'zp':0xC6,'zpx':0xD6,'abs':0xCE,'abx':0xDE},
 'ASL': {'acc':0x0A,'zp':0x06,'zpx':0x16,'abs':0x0E,'abx':0x1E},
 'LSR': {'acc':0x4A,'zp':0x46,'zpx':0x56,'abs':0x4E,'abx':0x5E},
 'ROL': {'acc':0x2A,'zp':0x26,'zpx':0x36,'abs':0x2E,'abx':0x3E},
 'ROR': {'acc':0x6A,'zp':0x66,'zpx':0x76,'abs':0x6E,'abx':0x7E},
 'JMP': {'abs':0x4C},
 'JMPI': {'abs':0x6C},
 'JSR': {'abs':0x20},
}
IMP = {
 'RTS':(0x60,'RTS'),
 'RTI':(0x40,'RTI'), 'BRK':(0x00,'BRK'), 'PHP':(0x08,'PHP'), 'PLP':(0x28,'PLP'),
 'PHA':(0x48,'PHA'), 'PLA':(0x68,'PLA'), 'TXS':(0x9A,'TXS'), 'TSX':(0xBA,'TSX'),
 'TAX':(0xAA,'TAX'), 'TXA':(0x8A,'TXA'), 'TAY':(0xA8,'TAY'), 'TYA':(0x98,'TYA'),
 'INX':(0xE8,'INX'), 'DEX':(0xCA,'DEX'), 'INY':(0xC8,'INY'), 'DEY':(0x88,'DEY'),
 'CLC':(0x18,'CLC'), 'SEC':(0x38,'SEC'), 'CLI':(0x58,'CLI'), 'SEI':(0x78,'SEI'),
 'CLV':(0xB8,'CLV'), 'CLD':(0xD8,'CLD'), 'SED':(0xF8,'SED'), 'NOP':(0xEA,'NOP'),
}
BR = {'BPL':0x10,'BMI':0x30,'BVC':0x50,'BVS':0x70,'BCC':0x90,'BCS':0xB0,'BNE':0xD0,'BEQ':0xF0}

rows = []
for act, modes in T.items():
    for mode, op in modes.items():
        rows.append((op, act, mode))
for name, (op, act) in IMP.items():
    rows.append((op, act, 'imp'))
for act, op in BR.items():
    rows.append((op, act, 'rel'))
rows.sort()

out = []
out.append("/* GENERATED. %d opcodes, one else-if each. */" % len(rows))
first = True
for op, act, mode in rows:
    if mode == 'acc':
        body = "do_%s(A_acc());" % act
    elif mode == 'imp':
        body = "do_%s();" % act
    elif mode == 'rel':
        body = "do_%s(A_rel());" % act
    else:
        body = "do_%s(A_%s());" % (act, mode)
    kw = "if" if first else "else if"
    first = False
    out.append("  %s (op == 0x%02X) { %s }" % (kw, op, body))
out.append("  else { /* whatever this was, pretend it did nothing */ }")
open('cpu_ops.h', 'w').write("\n".join(out) + "\n")
print("cpu_ops.h:", len(rows), "opcodes")
