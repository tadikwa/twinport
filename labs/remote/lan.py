"""TwinPort native wire constants, DNS-SD and out-of-band invitation."""
from dataclasses import dataclass
import base64
import ipaddress
import socket
import threading

import ifaddr
from cryptography import x509
from cryptography.hazmat.primitives import hashes
from zeroconf import IPVersion, ServiceBrowser, ServiceInfo, Zeroconf

SERVICE = "_twinport._tcp.local."
# LAN, plus the usual VPN ranges: Tailscale (100.64/10, CGNAT) and Hamachi (25/8).
PRIVATE = tuple(ipaddress.IPv4Network(n) for n in ("10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16",
                                                   "100.64.0.0/10", "25.0.0.0/8"))


def private(ip):
    try:
        return any(ipaddress.IPv4Address(ip) in subnet for subnet in PRIVATE)
    except ValueError:
        return False


def interfaces():
    return [(ip.ip, ip.network_prefix) for adapter in ifaddr.get_adapters() for ip in adapter.ips if private(ip.ip)]


def auto_bind():
    # UDP connect chooses the local IPv4 route without sending a datagram.
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
        try:
            probe.connect(("192.0.2.1", 9))
            preferred = probe.getsockname()[0]
        except OSError:
            preferred = ""
    for ip, prefix in interfaces():
        if ip == preferred:
            return ip, prefix
    found = interfaces()
    if len(found) == 1:
        return found[0]
    raise ValueError("Interface LAN ambiguë. Démarrez sur un réseau IPv4 privé ou indiquez --bind pour le banc.")


def b64(data):
    return base64.urlsafe_b64encode(data).decode("ascii")


def unb64(value, max_length):
    if not isinstance(value, str) or not value.isascii() or not 1 <= len(value) <= max_length:
        raise ValueError("bad encoded field")
    return base64.b64decode(value + "=" * (-len(value) % 4), altchars=b"-_", validate=True)


def ca_pin(ca):
    return x509.load_pem_x509_certificate(ca.encode("ascii")).fingerprint(hashes.SHA256())


def invite_text(host_id, ca, token):
    return ".".join(("twinport1", host_id, b64(ca_pin(ca)).rstrip("="), token))


def split_invite(text):
    prefix, identity, pin, token = text.strip().split(".")
    stamp = unb64(pin, 44)
    if (prefix != "twinport1" or len(identity) != 32 or bytes.fromhex(identity).hex() != identity
            or len(stamp) != 32 or len(token) != 22 or len(unb64(token, 22)) != 16):
        raise ValueError("invalid invitation")
    return identity, stamp, token


def tls_name(host_id):
    return f"twinport-{host_id}.invalid"


@dataclass(frozen=True)
class Endpoint:
    id: str
    label: str
    address: str
    port: int
    pair_port: int

    @property
    def origin(self):
        return f"https://{self.address}:{self.port}"


def advertisement(endpoint):
    return ServiceInfo(SERVICE, f"TwinPort-{endpoint.id}.{SERVICE}",
                       addresses=[socket.inet_aton(endpoint.address)], port=endpoint.port,
                       properties={"v": "2", "id": endpoint.id, "label": endpoint.label,
                                   "pair": str(endpoint.pair_port)},
                       server=f"twinport-{endpoint.id}.local.")


class Discovery:
    def __init__(self):
        ips = sorted({ip for ip, _ in interfaces()})
        if not ips:
            raise OSError("Aucune interface IPv4 privée.")
        self.zeroconf = Zeroconf(interfaces=ips, ip_version=IPVersion.V4Only)
        self.lock = threading.Lock()
        self.by_name = {}
        self.browser = ServiceBrowser(self.zeroconf, SERVICE, listener=self)

    def add_service(self, zc, kind, name):
        self.update_service(zc, kind, name)

    def update_service(self, zc, kind, name):
        info = zc.get_service_info(kind, name, timeout=800)
        if not info or info.properties.get(b"v") != b"2":
            return
        try:
            host_id = info.properties[b"id"].decode("ascii")
            if len(host_id) != 32 or bytes.fromhex(host_id).hex() != host_id:
                return
            label = info.properties[b"label"].decode("utf-8")[:62]
            pair = int(info.properties[b"pair"])
            addresses = [ip for ip in info.parsed_addresses(IPVersion.V4Only) if private(ip)]
            if not addresses or not 1024 <= pair <= 65535 or not 1024 <= info.port <= 65535:
                return
        except (ValueError, KeyError, TypeError):
            return
        with self.lock:
            self.by_name[name] = Endpoint(host_id, label, addresses[0], info.port, pair)

    def remove_service(self, _zc, _kind, name):
        with self.lock:
            self.by_name.pop(name, None)

    def snapshot(self):
        with self.lock:
            return tuple(self.by_name.values())

    def close(self):
        self.browser.cancel()
        self.zeroconf.close()
