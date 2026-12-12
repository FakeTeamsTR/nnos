#include "e1000.h"

#define PCI_CONFIG_ADDRESS 0x0CF8
#define PCI_CONFIG_DATA    0x0CFC
#define PCI_COMMAND        0x04
#define PCI_STATUS         0x06
#define PCI_INTERRUPT_LINE 0x3C

#define PCI_COMMAND_IO     0x0001u
#define PCI_COMMAND_MEMORY 0x0002u
#define PCI_COMMAND_MASTER 0x0004u

#define E1000_CTRL     0x0000u
#define E1000_STATUS   0x0008u
#define E1000_EERD     0x0014u
#define E1000_IMS      0x00D0u
#define E1000_ICR      0x00C0u
#define E1000_RCTL     0x0100u
#define E1000_TCTL     0x0400u
#define E1000_RDBAL    0x2800u
#define E1000_RDBAH    0x2804u
#define E1000_RDLEN    0x2808u
#define E1000_RDH      0x2810u
#define E1000_RDT      0x2818u
#define E1000_RDTR     0x2820u
#define E1000_TDBAL    0x3800u
#define E1000_TDBAH    0x3804u
#define E1000_TDLEN    0x3808u
#define E1000_TDH      0x3810u
#define E1000_TDT      0x3818u
#define E1000_RAL      0x5400u
#define E1000_RAH      0x5404u
#define E1000_TIPG     0x0410u

#define CTRL_RST       0x04000000u

#define RCTL_EN        0x00000002u
#define RCTL_BAM       0x00008000u
#define RCTL_BSIZE_2048 0u

#define TCTL_EN        0x00000002u
#define TCTL_PSP       0x00000008u

#define IMS_RXT0       0x00000080u
#define IMS_TXDW       0x00000001u

#define RX_RING_SIZE 32u
#define TX_RING_SIZE 16u
#define RX_BUFFER_SIZE 2048u

typedef struct __attribute__((packed))
{
    uint64_t address;
    uint16_t length;
    uint16_t checksum;
    uint8_t status;
    uint8_t errors;
    uint16_t special;
} E1000RxDescriptor;

typedef struct __attribute__((packed))
{
    uint64_t address;
    uint16_t length;
    uint8_t cso;
    uint8_t command;
    uint8_t status;
    uint8_t css;
    uint16_t special;
} E1000TxDescriptor;

static volatile uint32_t* mmio;
static uint8_t mac[6];
static int initialized;
static uint16_t rx_tail;
static uint16_t tx_tail;
extern void cpu_enable_irq(uint8_t line);

static E1000RxDescriptor rx_desc[RX_RING_SIZE]
    __attribute__((aligned(16)));
static E1000TxDescriptor tx_desc[TX_RING_SIZE]
    __attribute__((aligned(16)));
static uint8_t rx_buffers[RX_RING_SIZE][RX_BUFFER_SIZE]
    __attribute__((aligned(16)));
static uint8_t tx_buffer[TX_RING_SIZE][RX_BUFFER_SIZE]
    __attribute__((aligned(16)));

static uint32_t pci_read32(
    uint8_t bus, uint8_t device, uint8_t function, uint8_t offset)
{
    uint32_t address = 0x80000000u |
        ((uint32_t)bus << 16) | ((uint32_t)device << 11) |
        ((uint32_t)function << 8) | (offset & 0xFCu);
    __asm__ volatile ("outl %0, %1" : : "a"(address),
                      "Nd"((uint16_t)PCI_CONFIG_ADDRESS) : "memory");
    uint32_t value;
    __asm__ volatile ("inl %1, %0" : "=a"(value) :
                      "Nd"((uint16_t)PCI_CONFIG_DATA) : "memory");
    return value;
}

static void pci_write16(
    uint8_t bus, uint8_t device, uint8_t function,
    uint8_t offset, uint16_t value)
{
    uint32_t address = 0x80000000u |
        ((uint32_t)bus << 16) | ((uint32_t)device << 11) |
        ((uint32_t)function << 8) | (offset & 0xFCu);
    __asm__ volatile ("outl %0, %1" : : "a"(address),
                      "Nd"((uint16_t)PCI_CONFIG_ADDRESS) : "memory");
    __asm__ volatile ("outw %0, %1" : : "a"(value),
                      "Nd"((uint16_t)(PCI_CONFIG_DATA + (offset & 2u)))
                      : "memory");
}

static uint32_t mmio_read(uint32_t offset)
{
    return mmio[offset / 4u];
}

static void mmio_write(uint32_t offset, uint32_t value)
{
    mmio[offset / 4u] = value;
}

static void delay(uint32_t count)
{
    while (count--)
        __asm__ volatile ("pause");
}

static int read_eeprom_word(uint16_t offset, uint16_t* value)
{
    uint32_t command;
    uint32_t timeout = 100000;

    mmio_write(E1000_EERD,
               1u | ((uint32_t)offset << 8));
    do
    {
        command = mmio_read(E1000_EERD);
        if (command & (1u << 4))
        {
            *value = (uint16_t)(command >> 16);
            return 1;
        }
    } while (timeout--);
    return 0;
}

static void read_mac_address(void)
{
    uint16_t word;
    uint32_t low;
    uint32_t high;
    uint32_t i;

    for (i = 0; i < 3; i++)
    {
        if (read_eeprom_word((uint16_t)i, &word))
        {
            mac[i * 2u] = (uint8_t)word;
            mac[i * 2u + 1u] = (uint8_t)(word >> 8);
        }
        else
        {
            low = mmio_read(E1000_RAL);
            high = mmio_read(E1000_RAH);
            if ((low | high) != 0)
            {
                mac[0] = (uint8_t)low;
                mac[1] = (uint8_t)(low >> 8);
                mac[2] = (uint8_t)(low >> 16);
                mac[3] = (uint8_t)(low >> 24);
                mac[4] = (uint8_t)high;
                mac[5] = (uint8_t)(high >> 8);
            }
            return;
        }
    }
}

int e1000_initialize(void)
{
    uint16_t bus;
    uint8_t device;
    uint8_t function;
    uint32_t id;
    uint32_t bar;
    uint32_t command;
    uint32_t i;

    if (initialized)
        return 1;

    for (bus = 0; bus < 256 && !initialized; bus++)
    {
        for (device = 0; device < 32 && !initialized; device++)
        {
            id = pci_read32((uint8_t)bus, device, 0, 0);
            if ((id & 0xFFFFu) == 0xFFFFu)
                continue;
            if ((id & 0xFFFFu) != 0x8086u)
                continue;
            for (function = 0; function < 8 && !initialized; function++)
            {
                id = pci_read32((uint8_t)bus, device, function, 0);
                if ((id & 0xFFFFu) != 0x8086u)
                    continue;
                if ((id >> 16) != 0x100Eu &&
                    (id >> 16) != 0x100Fu &&
                    (id >> 16) != 0x10D3u)
                    continue;

                bar = pci_read32((uint8_t)bus, device, function, 0x10);
                if ((bar & 1u) || bar == 0)
                    continue;
                bar &= 0xFFFFFFF0u;
                mmio = (volatile uint32_t*)bar;

                command = pci_read32(
                    (uint8_t)bus, device, function, PCI_COMMAND);
                pci_write16(
                    (uint8_t)bus, device, function, PCI_COMMAND,
                    (uint16_t)((command & 0xFFFFu) |
                               PCI_COMMAND_MEMORY | PCI_COMMAND_MASTER));

                mmio_write(E1000_CTRL, mmio_read(E1000_CTRL) | CTRL_RST);
                delay(100000);
                mmio_write(E1000_IMS, 0);
                read_mac_address();

                for (i = 0; i < RX_RING_SIZE; i++)
                {
                    rx_desc[i].address = (uint64_t)(uint32_t)&rx_buffers[i][0];
                    rx_desc[i].status = 0;
                }
                for (i = 0; i < TX_RING_SIZE; i++)
                {
                    tx_desc[i].address =
                        (uint64_t)(uint32_t)&tx_buffer[i][0];
                    tx_desc[i].status = 1;
                }

                mmio_write(E1000_RDBAL, (uint32_t)&rx_desc[0]);
                mmio_write(E1000_RDBAH, 0);
                mmio_write(E1000_RDLEN, RX_RING_SIZE * sizeof(E1000RxDescriptor));
                mmio_write(E1000_RDH, 0);
                mmio_write(E1000_RDT, RX_RING_SIZE - 1u);

                mmio_write(E1000_TDBAL, (uint32_t)&tx_desc[0]);
                mmio_write(E1000_TDBAH, 0);
                mmio_write(E1000_TDLEN, TX_RING_SIZE * sizeof(E1000TxDescriptor));
                mmio_write(E1000_TDH, 0);
                mmio_write(E1000_TDT, 0);

                mmio_write(E1000_TIPG, 0x0060200Au);
                mmio_write(E1000_TCTL,
                           TCTL_EN | TCTL_PSP | (0x10u << 4) |
                           (0x40u << 12));
                mmio_write(E1000_RCTL,
                           RCTL_EN | RCTL_BAM | RCTL_BSIZE_2048);
                mmio_write(E1000_IMS, IMS_RXT0 | IMS_TXDW);
                {
                    uint32_t interrupt = pci_read32(
                        (uint8_t)bus, device, function,
                        PCI_INTERRUPT_LINE);
                    uint8_t interrupt_line =
                        (uint8_t)(interrupt & 0xFFu);
                    if (interrupt_line >= 0 && interrupt_line < 16)
                        cpu_enable_irq(interrupt_line);
                }
                initialized = 1;
            }
        }
    }
    return initialized;
}

int e1000_available(void)
{
    return initialized;
}

void e1000_get_mac(uint8_t output[6])
{
    uint32_t i;
    for (i = 0; i < 6; i++)
        output[i] = mac[i];
}

int e1000_send(const uint8_t* data, uint16_t length)
{
    uint16_t index;
    uint32_t i;

    if (!initialized || data == 0 || length == 0 ||
        length > RX_BUFFER_SIZE)
        return 0;

    index = tx_tail;
    if (!(tx_desc[index].status & 1u))
        return 0;

    for (i = 0; i < length; i++)
        tx_buffer[index][i] = data[i];
    tx_desc[index].length = length;
    tx_desc[index].cso = 0;
    tx_desc[index].command = 0x0Bu;
    tx_desc[index].status = 0;
    tx_tail = (uint16_t)((index + 1u) & (TX_RING_SIZE - 1u));
    mmio_write(E1000_TDT, tx_tail);
    return 1;
}

int e1000_receive(uint8_t* data, uint16_t capacity, uint16_t* length)
{
    uint16_t index;
    uint32_t i;
    uint16_t packet_length;

    if (!initialized || data == 0 || length == 0)
        return 0;

    index = rx_tail;
    if (!(rx_desc[index].status & 1u))
        return 0;

    packet_length = rx_desc[index].length;
    if (packet_length > capacity)
        packet_length = capacity;
    for (i = 0; i < packet_length; i++)
        data[i] = rx_buffers[index][i];
    rx_desc[index].status = 0;
    rx_tail = (uint16_t)((index + 1u) & (RX_RING_SIZE - 1u));
    mmio_write(E1000_RDT, rx_tail);
    *length = packet_length;
    return 1;
}

void e1000_poll(void)
{
    if (!initialized)
        return;
    mmio_read(E1000_ICR);
}
