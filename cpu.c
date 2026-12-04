#include "cpu_common.h"

/* 每个阶段通过 CPU 结构体中的暂存值传递数据。请补全以下六个阶段。 */
void fetch(CPU *cpu)
{
    uint64_t byte0 = read_mem(cpu, cpu->pc, 1);
    if (cpu->stat != AOK) return;
    cpu->icode = (int)(byte0 >> 4);
    cpu->ifun = (int)(byte0 & 15);

    // validate if the instruction is correct
    if (cpu->icode > I_POPQ) {
        cpu->stat = INS; 
        return;
    }
    else if (cpu->icode == I_ALU) {
        if (cpu->ifun > 3) {
            cpu->stat = INS; 
            return;
        }
    }
    else if (cpu->icode == I_RRMOVQ || cpu->icode == I_JMP) {
        if (cpu->ifun > 6) {
            cpu->stat = INS; 
            return;
        }
    }
    else if (cpu->ifun) {
        cpu->stat = INS; 
        return;
    }
    // halt
    if (cpu->icode == I_HALT) {
        cpu->stat = HLT;
        return;
    }

    //handle all instructions
    //nop ret
    if (cpu->icode == I_NOP || cpu->icode == I_RET) {
        cpu->valP = cpu->pc + 1;
        return;
    }
    // jmp call
    else if (cpu->icode == I_JMP || cpu->icode == I_CALL) {
        cpu->valC = read_mem(cpu, cpu->pc + 1, 8);
        if (cpu->stat != AOK) return;
        cpu->valP = cpu->pc + 9;
        return;
    }

    // set rigisters
    cpu->rA = RNONE; cpu->rB = RNONE;
    uint64_t byte1 = read_mem(cpu, cpu->pc + 1, 1);
    if (cpu->stat != AOK) return;
    cpu->rA = byte1 >> 4;
    cpu->rB = byte1 & 0xf;

    // push pop
    if (cpu->icode == I_PUSHQ || cpu->icode == I_POPQ) {
        if (cpu->rA == RNONE || cpu->rB != RNONE) {
            cpu->stat = INS;
            return;
        }
        cpu->valP = cpu->pc + 2;
        return;
    }

    // irmov
    if (cpu->icode == I_IRMOVQ) {
        if (cpu->rA != RNONE || cpu->rB == RNONE) {
            cpu->stat = INS;
            return;
        }
        cpu -> valC = read_mem(cpu, cpu->pc + 2, 8);
        if (cpu->stat != AOK) return;
        cpu->valP = cpu->pc + 10;
        return;
    }

    //rmmov mrmov
    else if (cpu->icode == I_RMMOVQ || cpu->icode == I_MRMOVQ) {
        if (cpu->rA == RNONE || cpu->rB == RNONE) {
            cpu->stat = INS;
            return;
        }
        cpu ->valC = read_mem(cpu, cpu->pc + 2, 8);
        if (cpu->stat != AOK) return;
        cpu->valP = cpu->pc + 10;
        return;
    }

    // rrmov alu
    else {
        if (cpu->rA == RNONE || cpu->rB == RNONE) {
            cpu->stat = INS;
            return;
        }
        cpu->valP = cpu->pc + 2;
        return;
    }
}

void decode(CPU *cpu)
{
    // set two register values
    cpu->valA = cpu->valB = 0;

    // get valA
    switch(cpu->icode) {
        case I_RRMOVQ : case I_RMMOVQ : case I_ALU : case I_PUSHQ :
            cpu->valA = cpu->reg[cpu->rA];
            break;
        case I_POPQ : case I_RET :
            cpu->valA = cpu->reg[RSP];
            break;
    }

    // get valB
    switch(cpu->icode) {
        case I_RMMOVQ : case I_MRMOVQ : case I_ALU :
            cpu->valB = cpu->reg[cpu->rB];
            break;
        case I_PUSHQ: case I_POPQ : case I_CALL : case I_RET :
            cpu->valB = cpu->reg[RSP];
            break;
    }
}

void execute(CPU *cpu)
{
    // set values
    cpu->valE = 0;
    cpu->cnd = 0;

    //get valE according to instructions
    switch(cpu->icode) {
        case I_ALU :
            switch(cpu->ifun) {
                case 0 : cpu->valE = cpu->valB + cpu->valA; break;
                case 1 : cpu->valE = cpu->valB - cpu->valA; break;
                case 2 : cpu->valE = cpu->valB & cpu->valA; break;
                case 3 : cpu->valE = cpu->valB ^ cpu->valA; break;
            }
            // set flags
            uint64_t res = cpu->valE;
            cpu->zf = res == 0;
            cpu->sf = (res >> 63) & 1;
            cpu->of = 0;
            if (cpu->ifun == 0) 
                cpu->of = (((cpu->valA ^ cpu->valE) & (cpu->valB ^ cpu->valE)) >> 63) & 1;
            else if (cpu->ifun == 1) 
                cpu->of = (((cpu->valA ^ cpu->valB) & (cpu->valB ^ cpu->valE)) >> 63) & 1;
            break;
        
        case I_RRMOVQ : 
            cpu->valE = cpu->valA;
            cpu->cnd = check_cond(cpu, cpu->ifun);
            break;
        case I_IRMOVQ :
            cpu->valE = cpu->valC;
            break;
        case I_RMMOVQ : case I_MRMOVQ :
            cpu->valE = cpu->valB + cpu->valC;
            break;
        case I_PUSHQ : case I_CALL :
            cpu->valE = cpu->valB - 8;
            break;
        case I_POPQ : case I_RET :
            cpu->valE = cpu->valB + 8;
            break;
        case I_JMP :
            cpu->cnd = check_cond(cpu, cpu->ifun);
            break;
    }


}

void memory_stage(CPU *cpu)
{
    // set valM
    cpu->valM = 0;

    // read or write memory according to instructions
    switch(cpu->icode) {
        case I_RMMOVQ : case I_PUSHQ :
            write_mem(cpu, cpu->valE, 8, cpu->valA);
            break;
        case I_CALL :
            write_mem(cpu, cpu->valE, 8, cpu->valP);
            break;
        case I_MRMOVQ :
            cpu->valM = read_mem(cpu, cpu->valE, 8);
            break;
        case I_POPQ : case I_RET :
            cpu->valM = read_mem(cpu, cpu->valA, 8);
            break;
    }
}

void write_back(CPU *cpu)
{
    // write valE
    switch (cpu->icode) {
    case I_RRMOVQ:
        if (cpu->cnd) cpu->reg[cpu->rB] = cpu->valE;
        break;
    case I_IRMOVQ : case I_ALU :
        cpu->reg[cpu->rB] = cpu->valE;
        break;
    case I_POPQ : case I_PUSHQ : case I_CALL : case I_RET :
        cpu->reg[RSP] = cpu->valE;
        break;
    }

    // write valM
    if (cpu->icode == I_MRMOVQ || cpu->icode == I_POPQ) cpu->reg[cpu->rA] = cpu->valM;
}

void update_pc(CPU *cpu)
{
    switch (cpu->icode)
    {
    case I_CALL:
        cpu->pc = cpu->valC;
        break;
    case I_JMP:
        cpu->pc = cpu->cnd ? cpu->valC : cpu->valP;
        break;
    case I_RET:
        cpu->pc = cpu->valM;
        return;
    default:
        cpu->pc = cpu->valP;
        break;
    }
}
