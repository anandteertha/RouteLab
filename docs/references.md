# Verified primary references

- [RFC 791, Internet Protocol](https://www.rfc-editor.org/rfc/rfc791): IPv4 version/IHL, total length, fragment bits, TTL, and header checksum.
- [RFC 792, Internet Control Message Protocol](https://www.rfc-editor.org/rfc/rfc792): ICMP error layout, checksum, and quotation of the original IP header plus 64 bits.
- [RFC 1812, Requirements for IP Version 4 Routers](https://www.rfc-editor.org/rfc/rfc1812): TTL forwarding, ICMP generation and suppression, destination unreachable, and fragmentation-needed MTU reporting. RouteLab implements an educational subset, not full RFC 1812 conformance.
- [Linux kernel TUN/TAP documentation](https://docs.kernel.org/networking/tuntap.html): `/dev/net/tun`, `TUNSETIFF`, TUN versus TAP, `IFF_NO_PI`, and device/descriptor lifetime.
- [Linux `setns(2)` manual](https://man7.org/linux/man-pages/man2/setns.2.html): namespace switching and required privileges.
- [Linux `network_namespaces(7)` manual](https://man7.org/linux/man-pages/man7/network_namespaces.7.html): namespace isolation of network devices and routes.

These sources were checked against the implemented packet path on 2026-10-02. The code does not claim complete conformance with any of these specifications.
