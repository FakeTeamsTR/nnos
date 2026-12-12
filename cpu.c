#include "types.h"
#include "cpu.h"

extern void cpu_load_gdt(const void* pointer);
extern void isr0(void);
extern void isr1(void);
extern void isr2(void);
extern void isr3(void);
extern void isr4(void);
extern void isr5(void);
extern void isr6(void);
extern void isr7(void);
extern void isr8(void);
extern void isr9(void);
extern void isr10(void);
extern void isr11(void);
extern void isr12(void);
extern void isr13(void);
extern void isr14(void);
extern void isr15(void);
extern void isr16(void);
extern void isr17(void);
extern void isr18(void);
extern void isr19(void);
extern void isr20(void);
extern void isr21(void);
extern void isr22(void);
extern void isr23(void);
extern void isr24(void);
extern void isr25(void);
extern void isr26(void);
extern void isr27(void);
extern void isr28(void);
extern void isr29(void);
extern void isr30(void);
extern void isr31(void);
extern void isr128(void);
extern void isr32(void);
extern void isr33(void);
extern void isr34(void);
extern void isr35(void);
extern void isr36(void);
extern void isr37(void);
extern void isr38(void);
extern void isr39(void);
extern void isr40(void);
extern void isr41(void);
extern void isr42(void);
extern void isr43(void);
extern void isr44(void);
extern void isr45(void);
extern void isr46(void);
extern void isr47(void);
extern void e1000_poll(void);

extern void print(const char* text);
extern void print_hex32(uint32_t value);

#define GDT_ENTRY_COUNT 6
#define IDT_ENTRY_COUNT 256
#define KERNEL_CODE_SELECTOR 0x08
#define KERNEL_DATA_SELECTOR 0x10
#define USER_CODE_SELECTOR 0x1B
#define USER_DATA_SELECTOR 0x23
#define TSS_SELECTOR 0x28

typedef struct __attribute__((packed))
{
    uint16_t limit_low;
    uint16_t base_low;
    uint8_t base_middle;
    uint8_t access;
    uint8_t granularity;
    uint8_t base_high;
} GdtEntry;

typedef struct __attribute__((packed))
{
    uint16_t limit;
    uint32_t base;
} DescriptorPointer;

typedef struct __attribute__((packed))
{
    uint16_t offset_low;
    uint16_t selector;
    uint8_t zero;
    uint8_t attributes;
    uint16_t offset_high;
} IdtEntry;

typedef struct __attribute__((packed))
{
    uint32_t previous;
    uint32_t esp0;
    uint32_t ss0;
    uint32_t esp1;
    uint32_t ss1;
    uint32_t esp2;
    uint32_t ss2;
    uint32_t cr3;
    uint32_t eip;
    uint32_t eflags;
    uint32_t eax;
    uint32_t ecx;
    uint32_t edx;
    uint32_t ebx;
    uint32_t esp;
    uint32_t ebp;
    uint32_t esi;
    uint32_t edi;
    uint32_t es;
    uint32_t cs;
    uint32_t ss;
    uint32_t ds;
    uint32_t fs;
    uint32_t gs;
    uint32_t ldt;
    uint16_t trap;
    uint16_t iomap_base;
} Tss32;

static GdtEntry gdt[GDT_ENTRY_COUNT];
static IdtEntry idt[IDT_ENTRY_COUNT];
static Tss32 tss;
static uint8_t ring0_stack[8192] __attribute__((aligned(16)));
volatile uint32_t cpu_user_active;

static void outb(uint16_t port, uint8_t value)
{
    __asm__ volatile ("outb %0, %1" : : "a"(value),
                      "Nd"(port) : "memory");
}

static uint8_t inb(uint16_t port)
{
    uint8_t value;
    __asm__ volatile ("inb %1, %0" : "=a"(value) :
                      "Nd"(port) : "memory");
    return value;
}

void cpu_enable_irq(uint8_t line)
{
    uint16_t port;
    uint8_t mask;

    if (line < 8)
    {
        port = 0x21;
        mask = inb(port);
        outb(port, (uint8_t)(mask & ~(1u << line)));
    }
    else if (line < 16)
    {
        port = 0xA1;
        mask = inb(port);
        outb(port, (uint8_t)(mask & ~(1u << (line - 8u))));
        mask = inb(0x21);
        outb(0x21, (uint8_t)(mask & ~(1u << 2)));
    }
}

static void set_gdt_entry(
    uint32_t index,
    uint32_t base,
    uint32_t limit,
    uint8_t access,
    uint8_t granularity)
{
    gdt[index].base_low = (uint16_t)(base & 0xFFFF);
    gdt[index].base_middle = (uint8_t)((base >> 16) & 0xFF);
    gdt[index].base_high = (uint8_t)((base >> 24) & 0xFF);
    gdt[index].limit_low = (uint16_t)(limit & 0xFFFF);
    gdt[index].granularity =
        (uint8_t)(((limit >> 16) & 0x0F) | (granularity & 0xF0));
    gdt[index].access = access;
}

static void set_idt_entry(
    uint32_t vector,
    void (*handler)(void),
    uint8_t attributes)
{
    uint32_t address = (uint32_t)handler;

    idt[vector].offset_low = (uint16_t)(address & 0xFFFF);
    idt[vector].selector = KERNEL_CODE_SELECTOR;
    idt[vector].zero = 0;
    idt[vector].attributes = attributes;
    idt[vector].offset_high = (uint16_t)(address >> 16);
}

static void set_tss_descriptor(void)
{
    uint32_t base = (uint32_t)&tss;
    uint32_t limit = sizeof(tss) - 1;

    set_gdt_entry(5, base, limit, 0x89, 0x00);
}

void cpu_initialize(void)
{
    DescriptorPointer gdt_pointer;
    DescriptorPointer idt_pointer;
    void (*const exception_handlers[32])(void) = {
        isr0, isr1, isr2, isr3, isr4, isr5, isr6, isr7,
        isr8, isr9, isr10, isr11, isr12, isr13, isr14, isr15,
        isr16, isr17, isr18, isr19, isr20, isr21, isr22, isr23,
        isr24, isr25, isr26, isr27, isr28, isr29, isr30, isr31
    };
    uint32_t i;

    cpu_user_active = 0;

    for (i = 0; i < GDT_ENTRY_COUNT; i++)
    {
        gdt[i].limit_low = 0;
        gdt[i].base_low = 0;
        gdt[i].base_middle = 0;
        gdt[i].access = 0;
        gdt[i].granularity = 0;
        gdt[i].base_high = 0;
    }

    set_gdt_entry(1, 0, 0xFFFFF, 0x9A, 0xCF);
    set_gdt_entry(2, 0, 0xFFFFF, 0x92, 0xCF);
    set_gdt_entry(3, 0, 0xFFFFF, 0xFA, 0xCF);
    set_gdt_entry(4, 0, 0xFFFFF, 0xF2, 0xCF);

    tss.esp0 = (uint32_t)(ring0_stack + sizeof(ring0_stack));
    tss.ss0 = KERNEL_DATA_SELECTOR;
    tss.iomap_base = sizeof(tss);
    set_tss_descriptor();

    gdt_pointer.limit = sizeof(gdt) - 1;
    gdt_pointer.base = (uint32_t)gdt;
    cpu_load_gdt(&gdt_pointer);

    for (i = 0; i < IDT_ENTRY_COUNT; i++)
    {
        idt[i].offset_low = 0;
        idt[i].selector = KERNEL_CODE_SELECTOR;
        idt[i].zero = 0;
        idt[i].attributes = 0;
        idt[i].offset_high = 0;
    }

    for (i = 0; i < 32; i++)
        set_idt_entry(i, exception_handlers[i], 0x8E);

    set_idt_entry(32, isr32, 0x8E);
    set_idt_entry(33, isr33, 0x8E);
    set_idt_entry(34, isr34, 0x8E);
    set_idt_entry(35, isr35, 0x8E);
    set_idt_entry(36, isr36, 0x8E);
    set_idt_entry(37, isr37, 0x8E);
    set_idt_entry(38, isr38, 0x8E);
    set_idt_entry(39, isr39, 0x8E);
    set_idt_entry(40, isr40, 0x8E);
    set_idt_entry(41, isr41, 0x8E);
    set_idt_entry(42, isr42, 0x8E);
    set_idt_entry(43, isr43, 0x8E);
    set_idt_entry(44, isr44, 0x8E);
    set_idt_entry(45, isr45, 0x8E);
    set_idt_entry(46, isr46, 0x8E);
    set_idt_entry(47, isr47, 0x8E);

    outb(0x20, 0x11);
    outb(0x21, 0x20);
    outb(0x21, 0x04);
    outb(0x21, 0x01);
    outb(0xA0, 0x11);
    outb(0xA1, 0x28);
    outb(0xA1, 0x02);
    outb(0xA1, 0x01);
    outb(0x21, 0xFF);
    outb(0xA1, 0xFF);

    set_idt_entry(128, isr128, 0xEE);
    idt_pointer.limit = sizeof(idt) - 1;
    idt_pointer.base = (uint32_t)idt;
    __asm__ volatile ("lidt %0" : : "m"(idt_pointer));
}

void cpu_prepare_user(void)
{
    tss.esp0 = (uint32_t)(ring0_stack + sizeof(ring0_stack));
    cpu_user_active = 1;
}

int cpu_exception_handler(CpuInterruptFrame* frame)
{
    if (frame->vector >= 32 && frame->vector < 48)
    {
        e1000_poll();
        if (frame->vector >= 40)
            outb(0xA0, 0x20);
        outb(0x20, 0x20);
        return 0;
    }
    if ((frame->cs & 3) == 3 && cpu_user_active)
    {
        if (frame->vector == 14)
            print("\nApplication terminated by invalid memory access.");
        else
            print("\nApplication terminated by CPU exception.");

        cpu_user_active = 0;
        return 1;
    }

    print("\nKernel exception: ");
    print_hex32(frame->vector);
    if (frame->vector == 14)
    {
        uint32_t fault_address;
        __asm__ volatile ("mov %%cr2, %0" : "=r"(fault_address));
        print(" at ");
        print_hex32(fault_address);
    }

    for (;;)
        __asm__ volatile ("cli; hlt");
}
