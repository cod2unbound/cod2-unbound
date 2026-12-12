"""Read an Authenticode signature's fields without trusting any certificate store.

The chain to a public root is Windows' to judge. This module checks what can
be checked anywhere: one SHA-256 signature, the signer's key really signed
it, an RFC 3161 time stamp that covers that signature, and who the signer
certificate names. Only RSA signatures are accepted (both signers use RSA).
"""

from dataclasses import dataclass
import hashlib
import struct


OID_SIGNED_DATA = "1.2.840.113549.1.7.2"
OID_CONTENT_TYPE = "1.2.840.113549.1.9.3"
OID_MESSAGE_DIGEST = "1.2.840.113549.1.9.4"
OID_RFC3161_TIMESTAMP = "1.3.6.1.4.1.311.3.3.1"
OID_NESTED_SIGNATURE = "1.3.6.1.4.1.311.2.4.1"
OID_SPC_INDIRECT_DATA = "1.3.6.1.4.1.311.2.1.4"
OID_CTL = "1.3.6.1.4.1.311.10.1"
OID_EKU = "2.5.29.37"
OID_CODE_SIGNING = "1.3.6.1.5.5.7.3.3"
OID_ORGANIZATION = "2.5.4.10"
OID_COMMON_NAME = "2.5.4.3"
RSA_KEY = "1.2.840.113549.1.1.1"
RSA_SIGNATURES = {RSA_KEY, "1.2.840.113549.1.1.11", "1.2.840.113549.1.1.12", "1.2.840.113549.1.1.13"}
DIGESTS = {
    "2.16.840.1.101.3.4.2.1": ("sha256", bytes.fromhex("3031300d060960864801650304020105000420"),
                               bytes.fromhex("302f300b0609608648016503040201" "0420")),
    "2.16.840.1.101.3.4.2.2": ("sha384", bytes.fromhex("3041300d060960864801650304020205000430"),
                               bytes.fromhex("303f300b0609608648016503040202" "0430")),
    "2.16.840.1.101.3.4.2.3": ("sha512", bytes.fromhex("3051300d060960864801650304020305000440"),
                               bytes.fromhex("304f300b0609608648016503040203" "0440")),
}
STRING_TAGS = {0x0C: "utf-8", 0x13: "ascii", 0x16: "ascii", 0x14: "latin-1", 0x1E: "utf-16-be"}


class SignatureError(ValueError):
    pass


class Node:
    """One DER element: its tag, the whole encoding and its contents."""

    def __init__(self, data, start=0, end=None):
        end = len(data) if end is None else end
        if end - start < 2:
            raise SignatureError("truncated DER element")
        tag = data[start]
        if tag & 0x1F == 0x1F:
            raise SignatureError("unsupported DER tag")
        length = data[start + 1]
        offset = start + 2
        if length & 0x80:
            count = length & 0x7F
            if not 1 <= count <= 4 or offset + count > end:
                raise SignatureError("invalid DER length")
            length = int.from_bytes(data[offset:offset + count], "big")
            offset += count
        if offset + length > end:
            raise SignatureError("DER element runs past its parent")
        self.tag = tag
        self.raw = data[start:offset + length]
        self.value = data[offset:offset + length]
        self.size = offset + length - start

    def children(self):
        if not self.tag & 0x20:
            raise SignatureError("expected a constructed DER element")
        items, position = [], 0
        while position < len(self.value):
            child = Node(self.value, position)
            items.append(child)
            position += child.size
        return items

    def expect(self, tag):
        if self.tag != tag:
            raise SignatureError(f"expected DER tag {tag:#x}, found {self.tag:#x}")
        return self


def parse(data):
    node = Node(data)
    if node.size != len(data):
        raise SignatureError("trailing bytes after DER element")
    return node


def oid(node):
    data = node.expect(0x06).value
    if not data:
        raise SignatureError("empty object identifier")
    arcs, value = [], 0
    for byte in data:
        value = (value << 7) | (byte & 0x7F)
        if not byte & 0x80:
            arcs.append(value)
            value = 0
    first = min(arcs[0] // 40, 2)
    return ".".join(map(str, [first, arcs[0] - 40 * first, *arcs[1:]]))


def integer(node):
    return int.from_bytes(node.expect(0x02).value, "big", signed=True)


def name_fields(node):
    fields = []
    for rdn in node.expect(0x30).children():
        for pair in rdn.expect(0x31).children():
            kind, value = pair.expect(0x30).children()
            codec = STRING_TAGS.get(value.tag)
            if codec is None:
                raise SignatureError("unsupported name string")
            fields.append((oid(kind), value.value.decode(codec)))
    return tuple(fields)


def field(fields, kind):
    values = [value for name, value in fields if name == kind]
    return values[0] if len(values) == 1 else None


@dataclass(frozen=True)
class Certificate:
    raw: bytes
    serial: int
    issuer_raw: bytes
    issuer: tuple
    subject: tuple
    modulus: int
    exponent: int
    usages: tuple

    @property
    def sha256(self):
        return hashlib.sha256(self.raw).hexdigest()

    @property
    def organization(self):
        return field(self.subject, OID_ORGANIZATION)

    @property
    def common_name(self):
        return field(self.subject, OID_COMMON_NAME)


def certificate(node):
    tbs = node.expect(0x30).children()[0].expect(0x30).children()
    if tbs[0].tag == 0xA0:
        tbs = tbs[1:]
    serial, _, issuer, _, subject, key = tbs[:6]
    algorithm, bits = key.expect(0x30).children()
    if oid(algorithm.children()[0]) != RSA_KEY:
        raise SignatureError("only RSA signer keys are supported")
    bits = bits.expect(0x03).value
    if bits[:1] != b"\x00":
        raise SignatureError("invalid public key bit string")
    modulus, exponent = parse(bits[1:]).children()
    usages = ()
    for extra in tbs[6:]:
        if extra.tag != 0xA3:
            continue
        for extension in extra.children()[0].expect(0x30).children():
            parts = extension.children()
            if oid(parts[0]) == OID_EKU:
                usages = tuple(oid(item) for item in parse(parts[-1].expect(0x04).value).children())
    return Certificate(node.raw, integer(serial), issuer.raw, name_fields(issuer), name_fields(subject),
                       integer(modulus), integer(exponent), usages)


def rsa_verify(cert, digest_oid, message, signature):
    name, prefix, short_prefix = DIGESTS[digest_oid]
    digest = hashlib.new(name, message).digest()
    size = (cert.modulus.bit_length() + 7) // 8
    if len(signature) != size or cert.exponent < 3:
        return False
    block = pow(int.from_bytes(signature, "big"), cert.exponent, cert.modulus).to_bytes(size, "big")
    for info in (prefix + digest, short_prefix + digest):
        padding = size - len(info) - 3
        if padding >= 8 and block == b"\x00\x01" + b"\xff" * padding + b"\x00" + info:
            return True
    return False


@dataclass(frozen=True)
class Signed:
    content_type: str
    content: Node
    signer: Certificate
    digest_oid: str
    signature: bytes
    unsigned: dict


def signed_data(info):
    """Verify a ContentInfo's only SignerInfo against its own certificate bag."""
    kind, wrapped = info.expect(0x30).children()[:2]
    if oid(kind) != OID_SIGNED_DATA:
        raise SignatureError("not a PKCS #7 SignedData")
    parts = wrapped.expect(0xA0).children()[0].expect(0x30).children()
    content_info = parts[2].expect(0x30).children()
    content_type = oid(content_info[0])
    if len(content_info) != 2:
        raise SignatureError("detached signatures are not expected here")
    content = content_info[1].expect(0xA0).children()[0]
    certificates = []
    for part in parts[3:-1]:
        if part.tag == 0xA0:
            certificates = [certificate(item) for item in part.children() if item.tag == 0x30]
    signers = parts[-1].expect(0x31).children()
    if len(signers) != 1:
        raise SignatureError("expected exactly one signer")
    items = signers[0].expect(0x30).children()
    issuer, serial = items[1].expect(0x30).children()
    candidates = [cert for cert in certificates
                  if cert.issuer_raw == issuer.raw and cert.serial == integer(serial)]
    if len(candidates) != 1:
        raise SignatureError("the signer certificate is not in the signature")
    signer = candidates[0]
    digest_oid = oid(items[2].children()[0])
    if digest_oid not in DIGESTS:
        raise SignatureError("unsupported digest algorithm")
    signed_attributes = items[3].expect(0xA0)
    if oid(items[4].children()[0]) not in RSA_SIGNATURES:
        raise SignatureError("only RSA PKCS #1 v1.5 signatures are supported")
    signature = items[5].expect(0x04).value
    attributes = {}
    for attribute in signed_attributes.children():
        name, values = attribute.expect(0x30).children()
        attributes[oid(name)] = values.expect(0x31).children()
    digest = hashlib.new(DIGESTS[digest_oid][0], content.value).digest()
    if [oid(value) for value in attributes.get(OID_CONTENT_TYPE, [])] != [content_type]:
        raise SignatureError("the signed content type does not match")
    if [value.expect(0x04).value for value in attributes.get(OID_MESSAGE_DIGEST, [])] != [digest]:
        raise SignatureError("the signed digest does not match the content")
    if not rsa_verify(signer, digest_oid, b"\x31" + signed_attributes.raw[1:], signature):
        raise SignatureError("the signer's key did not make this signature")
    unsigned = {}
    if len(items) > 6:
        for attribute in items[6].expect(0xA1).children():
            name, values = attribute.expect(0x30).children()
            unsigned[oid(name)] = values.expect(0x31).children()
    return Signed(content_type, content, signer, digest_oid, signature, unsigned)


@dataclass(frozen=True)
class Fields:
    kind: str
    signer: Certificate
    digest: str
    embedded_digest: str
    timestamp: str
    timestamp_signer: Certificate
    members: tuple = ()

    @property
    def identity(self):
        """What must be the same for every file one release signs.

        The issuing CA's own name is left out: the cloud service issues short-lived
        leaves from several sibling intermediates of one organisation.
        """
        return (self.signer.organization, self.signer.common_name,
                field(self.signer.issuer, OID_ORGANIZATION), tuple(sorted(set(self.signer.usages))))


def read(pkcs7):
    main = signed_data(parse(pkcs7))
    if main.digest_oid != "2.16.840.1.101.3.4.2.1":
        raise SignatureError("expected a SHA-256 signature")
    if OID_NESTED_SIGNATURE in main.unsigned:
        raise SignatureError("expected one signature, found a nested one")
    if OID_CODE_SIGNING not in main.signer.usages:
        raise SignatureError("the signer certificate is not for code signing")
    embedded, members = "", ()
    if main.content_type == OID_SPC_INDIRECT_DATA:
        algorithm, value = main.content.expect(0x30).children()[1].expect(0x30).children()
        if oid(algorithm.children()[0]) != "2.16.840.1.101.3.4.2.1":
            raise SignatureError("expected a SHA-256 file digest")
        embedded = value.expect(0x04).value.hex()
    elif main.content_type == OID_CTL:
        members = catalog_members(main.content)
    else:
        raise SignatureError("unexpected Authenticode content")
    tokens = main.unsigned.get(OID_RFC3161_TIMESTAMP, [])
    if len(tokens) != 1:
        raise SignatureError("expected one RFC 3161 time stamp")
    token = signed_data(tokens[0])
    info = parse(token.content.expect(0x04).value).children()
    imprint_algorithm, imprint = info[2].expect(0x30).children()
    imprint_oid = oid(imprint_algorithm.children()[0])
    if (imprint_oid not in DIGESTS or imprint.expect(0x04).value
            != hashlib.new(DIGESTS[imprint_oid][0], main.signature).digest()):
        raise SignatureError("the time stamp does not cover this signature")
    when = info[4].expect(0x18).value.decode("ascii")
    kind = "catalog" if main.content_type == OID_CTL else "program"
    return Fields(kind, main.signer, "sha256", embedded, when, token.signer, members)


def catalog_members(content):
    """List (file name, SHA-256) for each member of a catalog made by catalog.py."""
    members = []
    for entry in content.expect(0x30).children()[-1].expect(0x30).children():
        identifier, attributes = entry.expect(0x30).children()
        name = digest = None
        for attribute in attributes.expect(0x31).children():
            kind, values = attribute.expect(0x30).children()
            value = values.expect(0x31).children()[0]
            if oid(kind) == "1.3.6.1.4.1.311.12.2.1":
                text = value.expect(0x30).children()[2].expect(0x04).value.decode("utf-16-le")
                name = text.removesuffix("\0")
            elif oid(kind) == OID_SPC_INDIRECT_DATA:
                algorithm, hashed = value.expect(0x30).children()[1].expect(0x30).children()
                if oid(algorithm.children()[0]) != "2.16.840.1.101.3.4.2.1":
                    raise SignatureError("expected SHA-256 catalog members")
                digest = hashed.expect(0x04).value.hex()
        if name is None or digest != identifier.expect(0x04).value.hex():
            raise SignatureError("unreadable catalog member")
        members.append((name, digest))
    return tuple(sorted(members))


def pe_signature(path):
    """Return the one PKCS #7 blob in a PE's certificate table."""
    data = path.read_bytes()
    header = struct.unpack_from("<I", data, 0x3C)[0]
    if data[header:header + 4] != b"PE\0\0":
        raise SignatureError(f"{path.name}: not a PE file")
    optional = header + 24
    magic = struct.unpack_from("<H", data, optional)[0]
    if magic not in (0x10B, 0x20B):
        raise SignatureError(f"{path.name}: unknown PE optional header")
    directories = optional + (96 if magic == 0x10B else 112)
    offset, size = struct.unpack_from("<II", data, directories + 4 * 8)
    if not offset or size < 8 or offset + size > len(data):
        raise SignatureError(f"{path.name}: no signature")
    length, revision, kind = struct.unpack_from("<IHH", data, offset)
    if revision != 0x0200 or kind != 0x0002 or length > size or (length + 7) & ~7 != size:
        raise SignatureError(f"{path.name}: expected exactly one Authenticode certificate entry")
    return Node(data, offset + 8, offset + length).raw


def read_file(path):
    blob = path.read_bytes() if path.suffix.lower() == ".cat" else pe_signature(path)
    try:
        return read(blob)
    except (SignatureError, IndexError, ValueError, KeyError) as error:
        raise SignatureError(f"{path.name}: {error}") from None


def one_identity(records, expected):
    """Refuse a release whose files are not all signed by the one expected signer.

    records maps a relative path to Fields; expected is a predicate on the
    identity tuple. Returns the identity shared by every file.
    """
    if not records:
        raise SignatureError("no signed files to compare")
    identities = {}
    for name, fields in sorted(records.items()):
        identities.setdefault(fields.identity, []).append(name)
    if len(identities) != 1:
        counts = ", ".join(f"{len(names)} files such as {names[0]}" for names in identities.values())
        raise SignatureError(f"mixed signers in one release: {len(identities)} identities ({counts})")
    identity = next(iter(identities))
    if not expected(identity):
        raise SignatureError("every file has the same signer, but it is not the expected one")
    return identity
