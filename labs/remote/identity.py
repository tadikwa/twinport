"""TLS identity private to this host, shared only after authenticated pairing."""
from datetime import datetime, timedelta, timezone
from pathlib import Path
import secrets

from cryptography import x509
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric.ec import SECP256R1, generate_private_key
from cryptography.x509.oid import ExtendedKeyUsageOID, NameOID

from lan import tls_name


def save(path, data):
    tmp = path.with_suffix(path.suffix + ".tmp")
    tmp.write_bytes(data)
    tmp.replace(path)


def key_bytes(key):
    return key.private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8, serialization.NoEncryption())


def cert_name(text):
    return x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, text)])


def issue(state: Path):
    state.mkdir(parents=True, exist_ok=True)
    identifier = state / "host-id"
    ca_path, ca_key_path = state / "ca.pem", state / "ca-key.pem"
    leaf_path, leaf_key_path = state / "tls.pem", state / "tls-key.pem"
    now = datetime.now(timezone.utc)

    def cert(subject, issuer, key, days):
        return (x509.CertificateBuilder().subject_name(subject).issuer_name(issuer)
                .serial_number(x509.random_serial_number()).public_key(key.public_key())
                .not_valid_before(now - timedelta(minutes=5)).not_valid_after(now + timedelta(days=days)))

    if not identifier.exists():
        save(identifier, secrets.token_hex(16).encode("ascii"))
    host_id = identifier.read_text(encoding="ascii")
    name = tls_name(host_id)
    if ca_path.exists() != ca_key_path.exists():
        raise ValueError("Identité TLS incomplète. Restaurer les deux fichiers CA du dossier privé.")
    if not ca_path.exists():
        cak = generate_private_key(SECP256R1())
        lab = cert_name(f"TwinPort Labs {host_id[:8]}")
        signed = (cert(lab, lab, cak, 3650)
                  .add_extension(x509.BasicConstraints(ca=True, path_length=0), critical=True)
                  .add_extension(x509.KeyUsage(False, False, False, False, False, True, True, False, False), critical=True)
                  .add_extension(x509.SubjectKeyIdentifier.from_public_key(cak.public_key()), critical=False)
                  .sign(cak, hashes.SHA256()))
        save(ca_key_path, key_bytes(cak))
        save(ca_path, signed.public_bytes(serialization.Encoding.PEM))
    ca = x509.load_pem_x509_certificate(ca_path.read_bytes())
    if not leaf_key_path.exists() or not leaf_path.exists() or (
        x509.load_pem_x509_certificate(leaf_path.read_bytes()).not_valid_after_utc - now < timedelta(days=5)
    ):
        cak = serialization.load_pem_private_key(ca_key_path.read_bytes(), password=None)
        leafk = generate_private_key(SECP256R1())
        signed = (cert(cert_name(name), ca.subject, leafk, 90)
                  .add_extension(x509.BasicConstraints(ca=False, path_length=None), critical=True)
                  .add_extension(x509.KeyUsage(True, False, False, False, False, False, False, False, False), critical=True)
                  .add_extension(x509.ExtendedKeyUsage([ExtendedKeyUsageOID.SERVER_AUTH]), critical=False)
                  .add_extension(x509.SubjectAlternativeName([x509.DNSName(name)]), critical=False)
                  .add_extension(x509.AuthorityKeyIdentifier.from_issuer_public_key(cak.public_key()), critical=False)
                  .sign(cak, hashes.SHA256()))
        save(leaf_key_path, key_bytes(leafk))
        save(leaf_path, signed.public_bytes(serialization.Encoding.PEM))
    return host_id, ca_path.read_text(encoding="ascii"), leaf_path, leaf_key_path
