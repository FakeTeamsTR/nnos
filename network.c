#include "network.h"
#include "e1000.h"

#define FRAME_SIZE 1600u
#define ARP_CACHE_SIZE 8u

typedef struct
{
    uint8_t ip[4];
    uint8_t mac[6];
    uint32_t valid;
} ArpCacheEntry;

static uint8_t local_mac[6];
static uint8_t local_ip[4];
static ArpCacheEntry arp_cache[ARP_CACHE_SIZE];
static uint8_t receive_frame[FRAME_SIZE];
static uint16_t icmp_sequence;
static uint32_t ping_reply_sequence;
static uint32_t ping_reply_received;
static uint32_t dhcp_xid;
static uint8_t dhcp_offer_ip[4];
static uint8_t dhcp_server_ip[4];
static uint32_t dhcp_offer_received;
static uint32_t dhcp_ack_received;
static uint8_t dhcp_subnet[4];
static uint8_t dhcp_gateway[4];
static uint8_t dhcp_dns[4];
static uint32_t dhcp_lease_seconds;
static uint32_t dhcp_state;

#define DHCP_STATE_OFF 0u
#define DHCP_STATE_DISCOVERING 1u
#define DHCP_STATE_OFFER_RECEIVED 2u
#define DHCP_STATE_REQUESTING 3u
#define DHCP_STATE_BOUND 4u
#define DHCP_STATE_FAILED 5u

static int send_dhcp(uint8_t message_type);

static uint16_t load_be16(const uint8_t* p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static uint32_t load_be32(const uint8_t* p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | p[3];
}

static void store_be16(uint8_t* p, uint16_t value)
{
    p[0] = (uint8_t)(value >> 8);
    p[1] = (uint8_t)value;
}

static void store_be32(uint8_t* p, uint32_t value)
{
    p[0] = (uint8_t)(value >> 24);
    p[1] = (uint8_t)(value >> 16);
    p[2] = (uint8_t)(value >> 8);
    p[3] = (uint8_t)value;
}

static int ip_equal(const uint8_t a[4], const uint8_t b[4])
{
    return a[0] == b[0] && a[1] == b[1] &&
           a[2] == b[2] && a[3] == b[3];
}

static int ip_is_zero(const uint8_t ip[4])
{
    return ip[0] == 0 && ip[1] == 0 && ip[2] == 0 && ip[3] == 0;
}

static uint16_t checksum(const uint8_t* data, uint32_t length)
{
    uint32_t sum = 0;
    uint32_t i;

    for (i = 0; i + 1u < length; i += 2u)
        sum += (uint32_t)((uint16_t)data[i] << 8) | data[i + 1u];
    if (i < length)
        sum += (uint32_t)data[i] << 8;
    while (sum >> 16)
        sum = (sum & 0xFFFFu) + (sum >> 16);
    return (uint16_t)(~sum);
}

static int arp_lookup(const uint8_t ip[4], uint8_t mac[6])
{
    uint32_t i;
    for (i = 0; i < ARP_CACHE_SIZE; i++)
    {
        if (arp_cache[i].valid && ip_equal(arp_cache[i].ip, ip))
        {
            uint32_t j;
            for (j = 0; j < 6; j++)
                mac[j] = arp_cache[i].mac[j];
            return 1;
        }
    }
    return 0;
}

static void arp_cache_set(const uint8_t ip[4], const uint8_t mac[6])
{
    uint32_t i;
    uint32_t slot = 0;

    for (i = 0; i < ARP_CACHE_SIZE; i++)
    {
        if (arp_cache[i].valid && ip_equal(arp_cache[i].ip, ip))
        {
            slot = i;
            break;
        }
        if (!arp_cache[i].valid)
            slot = i;
    }
    arp_cache[slot].valid = 1;
    for (i = 0; i < 4; i++)
        arp_cache[slot].ip[i] = ip[i];
    for (i = 0; i < 6; i++)
        arp_cache[slot].mac[i] = mac[i];
}

static int ethernet_send(
    const uint8_t destination[6],
    uint16_t ether_type,
    const uint8_t* payload,
    uint16_t payload_length)
{
    uint8_t frame[FRAME_SIZE];
    uint32_t i;

    if (!e1000_available() || payload_length > FRAME_SIZE - 14u)
        return 0;
    for (i = 0; i < 6; i++)
    {
        frame[i] = destination[i];
        frame[6u + i] = local_mac[i];
    }
    store_be16(frame + 12, ether_type);
    for (i = 0; i < payload_length; i++)
        frame[14u + i] = payload[i];
    return e1000_send(frame, (uint16_t)(14u + payload_length));
}

static void send_arp_request(const uint8_t target_ip[4])
{
    uint8_t arp[28];
    uint8_t broadcast[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
    uint32_t i;

    store_be16(arp, 1);
    store_be16(arp + 2, 0x0800);
    arp[4] = 6;
    arp[5] = 4;
    store_be16(arp + 6, 1);
    for (i = 0; i < 6; i++)
        arp[8u + i] = local_mac[i];
    for (i = 0; i < 4; i++)
        arp[14u + i] = local_ip[i];
    for (i = 0; i < 6; i++)
        arp[18u + i] = 0;
    for (i = 0; i < 4; i++)
        arp[24u + i] = target_ip[i];
    ethernet_send(broadcast, 0x0806, arp, sizeof(arp));
}

static void handle_arp(const uint8_t* payload, uint16_t length)
{
    uint8_t broadcast[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
    uint8_t reply[28];
    uint32_t i;

    if (length < 28u || load_be16(payload) != 1 ||
        load_be16(payload + 2) != 0x0800 ||
        payload[4] != 6 || payload[5] != 4)
        return;
    arp_cache_set(payload + 14, payload + 8);

    if (load_be16(payload + 6) == 1 &&
        ip_equal(payload + 24, local_ip) &&
        !ip_is_zero(local_ip))
    {
        store_be16(reply, 1);
        store_be16(reply + 2, 0x0800);
        reply[4] = 6;
        reply[5] = 4;
        store_be16(reply + 6, 2);
        for (i = 0; i < 6; i++)
            reply[8u + i] = local_mac[i];
        for (i = 0; i < 4; i++)
            reply[14u + i] = local_ip[i];
        for (i = 0; i < 6; i++)
            reply[18u + i] = payload[8u + i];
        for (i = 0; i < 4; i++)
            reply[24u + i] = payload[14u + i];
        ethernet_send(payload + 8, 0x0806, reply, sizeof(reply));
    }
}

static uint16_t udp_checksum(
    const uint8_t src[4],
    const uint8_t dst[4],
    const uint8_t* udp,
    uint16_t udp_length)
{
    uint8_t pseudo[340];
    uint32_t i;

    if (udp_length > sizeof(pseudo) - 12u)
        return 0;
    for (i = 0; i < 4; i++)
    {
        pseudo[i] = src[i];
        pseudo[4u + i] = dst[i];
    }
    pseudo[8] = 0;
    pseudo[9] = 17;
    store_be16(pseudo + 10, udp_length);
    for (i = 0; i < udp_length; i++)
        pseudo[12u + i] = udp[i];
    {
        uint16_t result = checksum(pseudo, (uint32_t)(12u + udp_length));
        return result ? result : 0xFFFFu;
    }
}

static int send_udp(
    const uint8_t dst_ip[4],
    uint16_t src_port,
    uint16_t dst_port,
    const uint8_t* payload,
    uint16_t payload_length)
{
    uint8_t packet[576];
    uint8_t dst_mac[6];
    uint16_t udp_length = (uint16_t)(8u + payload_length);
    uint32_t i;
    uint32_t header_index;
    uint32_t data_index;
    uint32_t checksum_result;

    if (payload_length > sizeof(packet) - 28u)
        return 0;
    header_index = 14u;
    data_index = 34u;
    if (ip_is_zero(local_ip))
    {
        for (i = 0; i < 6; i++)
            dst_mac[i] = 0xFF;
    }
    else if (!arp_lookup(dst_ip, dst_mac))
        return 0;

    packet[header_index] = 0x45;
    packet[header_index + 1u] = 0;
    store_be16(packet + header_index + 2u,
               (uint16_t)(20u + udp_length));
    store_be16(packet + header_index + 4u, 1);
    store_be16(packet + header_index + 6u, 0);
    packet[header_index + 8u] = 64;
    packet[header_index + 9u] = 17;
    store_be16(packet + header_index + 10u, 0);
    for (i = 0; i < 4; i++)
    {
        packet[header_index + 12u + i] = local_ip[i];
        packet[header_index + 16u + i] = dst_ip[i];
    }
    store_be16(packet + header_index + 10u,
               checksum(packet + header_index, 20));

    store_be16(packet + data_index, src_port);
    store_be16(packet + data_index + 2u, dst_port);
    store_be16(packet + data_index + 4u, udp_length);
    store_be16(packet + data_index + 6u, 0);
    for (i = 0; i < payload_length; i++)
        packet[data_index + 8u + i] = payload[i];
    checksum_result = udp_checksum(
        local_ip, dst_ip, packet + data_index, udp_length);
    store_be16(packet + data_index + 6u, (uint16_t)checksum_result);
    if (checksum_result == 0)
        store_be16(packet + data_index + 6u, 0);

    return ethernet_send(
        dst_mac, 0x0800, packet + header_index,
        (uint16_t)(20u + udp_length));
}

static void handle_icmp(
    const uint8_t* ip_packet,
    uint16_t ip_length)
{
    const uint8_t* icmp = ip_packet + 20;
    uint16_t icmp_length = (uint16_t)(ip_length - 20u);
    uint8_t reply[576];
    uint16_t reply_length;
    uint8_t dst_mac[6];
    uint32_t i;

    if (icmp_length < 8u)
        return;
    if (icmp[0] == 8)
    {
        reply_length = 20u + icmp_length;
        if (reply_length > sizeof(reply))
            return;
        for (i = 0; i < 20u; i++)
            reply[i] = ip_packet[i];
        reply[0] = 0x45;
        reply[1] = 0;
        store_be16(reply + 2, reply_length);
        store_be16(reply + 4, 1);
        store_be16(reply + 6, 0);
        reply[8] = 64;
        reply[9] = 1;
        for (i = 0; i < 4; i++)
        {
            reply[12u + i] = ip_packet[16u + i];
            reply[16u + i] = ip_packet[12u + i];
        }
        store_be16(reply + 10, 0);
        store_be16(reply + 10, checksum(reply, 20));
        for (i = 0; i < icmp_length; i++)
            reply[20u + i] = icmp[i];
        reply[20] = 0;
        store_be16(reply + 22, 0);
        store_be16(reply + 22, checksum(reply + 20, icmp_length));

        if (arp_lookup(ip_packet + 12, dst_mac))
            ethernet_send(
                dst_mac, 0x0800, reply,
                (uint16_t)(20u + icmp_length));
    }
    else if (icmp[0] == 0)
    {
        ping_reply_sequence =
            ((uint32_t)icmp[6] << 8) | icmp[7];
        ping_reply_received = 1;
    }
}

static void handle_dhcp(
    const uint8_t* udp,
    uint16_t udp_length)
{
    uint32_t xid;
    uint32_t i;
    uint8_t message_type = 0;
    const uint8_t* dhcp;

    if (udp_length < 248u)
        return;
    dhcp = udp + 8;
    xid = load_be32(dhcp + 4);
    if (xid != dhcp_xid)
        return;
    if (dhcp[0] != 2)
        return;
    if (load_be32(dhcp + 236) != 0x63825363u)
        return;
    i = 240u;
    while (i + 1u < udp_length - 8u)
    {
        uint8_t option = dhcp[i];
        uint8_t length;
        if (option == 255)
            break;
        if (option == 0)
        {
            i++;
            continue;
        }
        if (i + 1u >= udp_length - 8u)
            break;
        length = dhcp[i + 1u];
        if (i + 2u + length > udp_length - 8u)
            break;
        if (option == 53 && length >= 1)
            message_type = dhcp[i + 2u];
        else if (option == 54 && length >= 4)
        {
            for (uint32_t j = 0; j < 4; j++)
                dhcp_server_ip[j] = dhcp[i + 2u + j];
        }
        else if (option == 1 && length >= 4)
        {
            for (uint32_t j = 0; j < 4; j++)
                dhcp_subnet[j] = dhcp[i + 2u + j];
        }
        else if (option == 3 && length >= 4)
        {
            for (uint32_t j = 0; j < 4; j++)
                dhcp_gateway[j] = dhcp[i + 2u + j];
        }
        else if (option == 6 && length >= 4)
        {
            for (uint32_t j = 0; j < 4; j++)
                dhcp_dns[j] = dhcp[i + 2u + j];
        }
        else if (option == 51 && length >= 4)
        {
            dhcp_lease_seconds = load_be32(dhcp + i + 2u);
        }
        i += 2u + length;
    }
    if (message_type == 2)
    {
        for (i = 0; i < 4; i++)
            dhcp_offer_ip[i] = dhcp[16u + i];
        if (!dhcp_offer_received)
            send_dhcp(3);
        dhcp_offer_received = 1;
        dhcp_state = DHCP_STATE_OFFER_RECEIVED;
    }
    else if (message_type == 0 &&
             !ip_is_zero(dhcp + 16))
    {
        for (i = 0; i < 4; i++)
            dhcp_offer_ip[i] = dhcp[16u + i];
        if (!dhcp_offer_received)
            send_dhcp(3);
        dhcp_offer_received = 1;
        dhcp_state = DHCP_STATE_OFFER_RECEIVED;
    }
    else if (message_type == 5)
    {
        for (i = 0; i < 4; i++)
            local_ip[i] = dhcp[16u + i];
        if (ip_is_zero(dhcp_subnet))
        {
            dhcp_subnet[0] = 255;
            dhcp_subnet[1] = 255;
            dhcp_subnet[2] = 255;
            dhcp_subnet[3] = 0;
        }
        if (ip_is_zero(dhcp_gateway))
        {
            dhcp_gateway[0] = local_ip[0];
            dhcp_gateway[1] = local_ip[1];
            dhcp_gateway[2] = local_ip[2];
            dhcp_gateway[3] = 2;
        }
        if (ip_is_zero(dhcp_dns))
        {
            dhcp_dns[0] = local_ip[0];
            dhcp_dns[1] = local_ip[1];
            dhcp_dns[2] = local_ip[2];
            dhcp_dns[3] = 3;
        }
        dhcp_ack_received = 1;
        dhcp_state = DHCP_STATE_BOUND;
    }
}

static void handle_ipv4(const uint8_t* packet, uint16_t length)
{
    uint16_t total_length;
    uint16_t header_length;
    uint16_t src_port;
    uint16_t dst_port;

    if (length < 20u || (packet[0] >> 4) != 4)
        return;
    header_length = (uint16_t)((packet[0] & 15u) * 4u);
    if (header_length < 20u || length < header_length)
        return;
    total_length = load_be16(packet + 2);
    if (total_length < header_length || length < total_length)
        return;
    if (checksum(packet, header_length) != 0)
        return;

    if (packet[9] == 1)
        handle_icmp(packet, total_length);
    else if (packet[9] == 17)
    {
        const uint8_t* udp = packet + header_length;
        uint16_t udp_length = (uint16_t)(total_length - header_length);
        if (udp_length < 8u)
            return;
        src_port = load_be16(udp);
        dst_port = load_be16(udp + 2);
        if (src_port == 67 && dst_port == 68)
        {
            const uint8_t* dhcp_reply = udp + 8;
            if (udp_length >= 248u &&
                dhcp_reply[0] == 2 &&
                load_be32(dhcp_reply + 4) == dhcp_xid &&
                !ip_is_zero(dhcp_reply + 16))
            {
                uint32_t j;
                for (j = 0; j < 4; j++)
                    dhcp_offer_ip[j] = dhcp_reply[16u + j];
                if (!dhcp_offer_received)
                    send_dhcp(3);
                dhcp_offer_received = 1;
                dhcp_state = DHCP_STATE_OFFER_RECEIVED;
            }
            handle_dhcp(udp, udp_length);
        }
    }
}

static void handle_frame(const uint8_t* frame, uint16_t length)
{
    uint16_t ether_type;

    if (length < 14u)
        return;
    ether_type = load_be16(frame + 12);
    if (ether_type == 0x0806)
        handle_arp(frame + 14, (uint16_t)(length - 14u));
    else if (ether_type == 0x0800)
        handle_ipv4(frame + 14, (uint16_t)(length - 14u));
}

static uint32_t next_xid(void)
{
    dhcp_xid++;
    if (dhcp_xid == 0)
        dhcp_xid = 1;
    return dhcp_xid;
}

static int send_dhcp(uint8_t message_type)
{
    uint8_t packet[320];
    uint32_t i;
    uint32_t offset;
    uint8_t broadcast_ip[4] = { 255, 255, 255, 255 };
    uint8_t broadcast_mac[6] = { 255, 255, 255, 255, 255, 255 };

    for (i = 0; i < sizeof(packet); i++)
        packet[i] = 0;
    packet[0] = 1;
    packet[1] = 1;
    packet[2] = 6;
    packet[3] = 0;
    store_be32(packet + 4, dhcp_xid);
    store_be16(packet + 10, 0x8000);
    for (i = 0; i < 6; i++)
        packet[28u + i] = local_mac[i];
    store_be32(packet + 236, 0x63825363u);
    offset = 240;
    packet[offset++] = 53;
    packet[offset++] = 1;
    packet[offset++] = message_type;
    packet[offset++] = 57;
    packet[offset++] = 2;
    packet[offset++] = 1;
    packet[offset++] = 0;
    packet[offset++] = 61;
    packet[offset++] = 7;
    packet[offset++] = 1;
    for (i = 0; i < 6; i++)
        packet[offset++] = local_mac[i];
    packet[offset++] = 55;
    packet[offset++] = 5;
    packet[offset++] = 1;
    packet[offset++] = 3;
    packet[offset++] = 6;
    packet[offset++] = 15;
    packet[offset++] = 51;
    if (message_type == 3)
    {
        packet[offset++] = 50;
        packet[offset++] = 4;
        for (i = 0; i < 4; i++)
            packet[offset++] = dhcp_offer_ip[i];
        packet[offset++] = 54;
        packet[offset++] = 4;
        for (i = 0; i < 4; i++)
            packet[offset++] = dhcp_server_ip[i];
    }
    packet[offset++] = 255;

    if (ip_is_zero(local_ip))
    {
        uint8_t udp_packet[328];
        uint8_t zero_ip[4] = { 0, 0, 0, 0 };
        uint8_t broadcast_ip[4] = { 255, 255, 255, 255 };
        uint16_t udp_length = (uint16_t)(8u + offset);
        uint16_t udp_checksum_value;
        store_be16(udp_packet, 68);
        store_be16(udp_packet + 2, 67);
        store_be16(udp_packet + 4, udp_length);
        for (i = 0; i < offset; i++)
            udp_packet[8u + i] = packet[i];
        store_be16(udp_packet + 6, 0);
        udp_checksum_value = udp_checksum(
            zero_ip, broadcast_ip, udp_packet, udp_length);
        store_be16(udp_packet + 6, udp_checksum_value);

        {
            uint8_t ip_packet[348];
            uint32_t j;
            for (j = 0; j < sizeof(ip_packet); j++)
                ip_packet[j] = 0;
            ip_packet[0] = 0x45;
            ip_packet[1] = 0;
            store_be16(ip_packet + 4, 1);
            store_be16(ip_packet + 6, 0);
            ip_packet[8] = 64;
            ip_packet[9] = 17;
            store_be16(ip_packet + 10, 0);
            for (j = 0; j < 4; j++)
            {
                ip_packet[12u + j] = 0;
                ip_packet[16u + j] = 255;
            }
            store_be16(ip_packet + 2,
                       (uint16_t)(20u + udp_length));
            store_be16(ip_packet + 10,
                       checksum(ip_packet, 20));
            for (j = 0; j < udp_length; j++)
                ip_packet[20u + j] = udp_packet[j];
            ethernet_send(
                broadcast_mac, 0x0800, ip_packet,
                (uint16_t)(20u + udp_length));
            return 1;
        }
    }
    return send_udp(
        broadcast_ip, 68, 67, packet, (uint16_t)offset);
}

void network_initialize(void)
{
    uint32_t i;
    dhcp_xid = 0;
    dhcp_state = DHCP_STATE_OFF;
    dhcp_offer_received = 0;
    dhcp_ack_received = 0;
    dhcp_lease_seconds = 0;
    for (i = 0; i < 6; i++)
        local_mac[i] = 0;
    for (i = 0; i < 4; i++)
    {
        local_ip[i] = 0;
        dhcp_offer_ip[i] = 0;
        dhcp_server_ip[i] = 0;
        dhcp_subnet[i] = 0;
        dhcp_gateway[i] = 0;
        dhcp_dns[i] = 0;
    }
    for (i = 0; i < ARP_CACHE_SIZE; i++)
        arp_cache[i].valid = 0;

    if (e1000_initialize())
    {
        e1000_get_mac(local_mac);
        network_dhcp_configure();
    }
}

void network_poll(void)
{
    uint16_t length;
    if (!e1000_available())
        return;
    e1000_poll();
    while (e1000_receive(receive_frame, sizeof(receive_frame), &length))
        handle_frame(receive_frame, length);
}

int network_available(void)
{
    return e1000_available();
}

void network_get_mac(uint8_t mac[6])
{
    uint32_t i;
    for (i = 0; i < 6; i++)
        mac[i] = local_mac[i];
}

void network_get_ip(uint8_t ip[4])
{
    uint32_t i;
    for (i = 0; i < 4; i++)
        ip[i] = local_ip[i];
}

void network_get_subnet_mask(uint8_t mask[4])
{
    uint32_t i;
    for (i = 0; i < 4; i++)
        mask[i] = dhcp_subnet[i];
}

void network_get_gateway(uint8_t gateway[4])
{
    uint32_t i;
    for (i = 0; i < 4; i++)
        gateway[i] = dhcp_gateway[i];
}

void network_get_dns(uint8_t dns[4])
{
    uint32_t i;
    for (i = 0; i < 4; i++)
        dns[i] = dhcp_dns[i];
}

const char* network_dhcp_status(void)
{
    if (dhcp_state == DHCP_STATE_BOUND)
        return "BOUND";
    if (dhcp_state == DHCP_STATE_DISCOVERING)
        return "DISCOVERING";
    if (dhcp_state == DHCP_STATE_OFFER_RECEIVED)
        return "OFFER";
    if (dhcp_state == DHCP_STATE_REQUESTING)
        return "REQUESTING";
    if (dhcp_state == DHCP_STATE_FAILED)
        return "FAILED";
    return "OFF";
}

int network_ping(const uint8_t ip[4])
{
    uint8_t dst_mac[6];
    uint8_t frame[64];
    uint32_t i;
    uint32_t timeout;

    if (!e1000_available())
        return 0;
    if (!arp_lookup(ip, dst_mac))
    {
        send_arp_request(ip);
        for (timeout = 0; timeout < 100000 && !arp_lookup(ip, dst_mac); timeout++)
            network_poll();
        if (!arp_lookup(ip, dst_mac))
            return 0;
    }

    for (i = 0; i < sizeof(frame); i++)
        frame[i] = 0;
    frame[0] = 0x45;
    store_be16(frame + 2, 64);
    store_be16(frame + 4, 1);
    frame[8] = 64;
    frame[9] = 1;
    for (i = 0; i < 4; i++)
    {
        frame[12u + i] = local_ip[i];
        frame[16u + i] = ip[i];
    }
    store_be16(frame + 10, 0);
    store_be16(frame + 10, checksum(frame, 20));

    frame[20] = 8;
    frame[21] = 0;
    store_be16(frame + 22, 0);
    store_be16(frame + 24, 1);
    icmp_sequence++;
    store_be16(frame + 26, icmp_sequence);
    ping_reply_received = 0;
    ping_reply_sequence = 0;
    store_be16(frame + 22, checksum(frame + 20, 44));

    if (!ethernet_send(dst_mac, 0x0800, frame, 64))
        return 0;
    for (timeout = 0; timeout < 500000; timeout++)
    {
        network_poll();
        if (ping_reply_received)
            return 1;
    }
    return 0;
}

int network_dhcp_configure(void)
{
    uint32_t timeout;
    uint32_t attempt;

    if (!e1000_available())
        return 0;

    for (attempt = 0; attempt < 3u; attempt++)
    {
        dhcp_offer_received = 0;
        dhcp_ack_received = 0;
        dhcp_state = DHCP_STATE_DISCOVERING;
        next_xid();
        send_dhcp(1);

        for (timeout = 0;
             timeout < 500000u && !dhcp_offer_received;
             timeout++)
            network_poll();
        if (!dhcp_offer_received)
            continue;

        dhcp_state = DHCP_STATE_REQUESTING;
        send_dhcp(3);
        for (timeout = 0;
             timeout < 500000u && !dhcp_ack_received;
             timeout++)
            network_poll();
        if (dhcp_ack_received)
            return 1;
    }

    dhcp_state = DHCP_STATE_FAILED;
    return 0;
}
