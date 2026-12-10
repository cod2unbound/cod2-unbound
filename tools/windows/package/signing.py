"""Sign the release with Jsign, then verify it independently.

Lab mode signs in this container with a disposable certificate and verifies
each file's chain with osslsigncode against that certificate. Production
mode sends files to the signing service container and inspects each
signature's fields; the chain to Microsoft's root is checked on Windows.
"""

from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
from pathlib import Path
import re
import subprocess
import tempfile
import threading
import time

from release import sha256
import signature_fields


def openssl(command, work):
    return subprocess.run(["openssl", *command], cwd=work, check=True,
                          capture_output=True).stdout


@contextmanager
def test_authority(work):
    # Separate disposable code-signing and RFC 3161 roots. No public TSA or cloud account.
    with tempfile.TemporaryDirectory(prefix="keys-", dir=work) as location:
        p = Path(location)
        for name, eku in (("code", "codeSigning"), ("tsa", "timeStamping")):
            openssl(["req", "-new", "-x509", "-newkey", "rsa:3072", "-nodes", "-days", "7",
                     "-subj", f"/CN=CoD2 Unbound Package Test {name}",
                     "-addext", "basicConstraints=critical,CA:FALSE",
                     "-addext", "keyUsage=critical,digitalSignature",
                     "-addext", f"extendedKeyUsage=critical,{eku}",
                     "-keyout", f"{name}.key", "-out", f"{name}.pem"], p)
        (p / "tsa.serial").write_text("01\n")
        (p / "tsa.cnf").write_text(f"""[tsa]
default_tsa = local
[local]
serial = {p}/tsa.serial
signer_cert = {p}/tsa.pem
signer_key = {p}/tsa.key
signer_digest = sha256
default_policy = 1.3.6.1.4.1.0
digests = sha256
""")
        for name in ("code", "tsa"):
            (work / f"test-{name}.pem").write_bytes((p / f"{name}.pem").read_bytes())

        class Timestamp(BaseHTTPRequestHandler):
            def log_message(self, format, *args):
                pass

            def do_POST(self):
                (p / "request.tsq").write_bytes(self.rfile.read(int(self.headers["Content-Length"])))
                data = openssl(["ts", "-reply", "-config", "tsa.cnf", "-queryfile", "request.tsq"], p)
                self.send_response(200)
                self.send_header("Content-Type", "application/timestamp-reply")
                self.send_header("Content-Length", str(len(data)))
                self.end_headers()
                self.wfile.write(data)

        with HTTPServer(("127.0.0.1", 0), Timestamp) as http:
            worker = threading.Thread(target=http.serve_forever)
            worker.start()
            try:
                yield [
                    "--keyfile", p / "code.key", "--certfile", p / "code.pem",
                    "--tsaurl", f"http://127.0.0.1:{http.server_port}", "--tsmode", "RFC3161",
                ], work / "test-code.pem", work / "test-tsa.pem"
            finally:
                http.shutdown()
                worker.join()


class Signer:
    def __init__(self, jar, options, code_root, tsa_root, report):
        self.jar = jar
        self.options = options
        self.code_root = code_root
        self.tsa_root = tsa_root
        self.report = report

    def sign(self, paths):
        # The launcher includes hundreds of runtime DLLs. Bound each signing invocation.
        for start in range(0, len(paths), 48):
            batch = paths[start:start + 48]
            subprocess.run(["java", "-jar", self.jar, "sign", "--alg", "SHA-256",
                            "--replace", "--name", "CoD2 Unbound", *self.options, *batch],
                           check=True, timeout=600)
            for path in batch:
                self.verify(path)

    def verify(self, path):
        result = subprocess.run(
            ["osslsigncode", "verify", "-verbose", "-CAfile", self.code_root,
             "-TSA-CAfile", self.tsa_root, "-in", path],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=120,
        )
        with self.report.open("a") as log:
            log.write(f"\n{path}\n{result.stdout}")
        result.check_returncode()
        if not re.search(r"(?mi)^Message digest algorithm\s*:\s*SHA256\s*$", result.stdout):
            raise ValueError(f"{path}: expected a SHA-256 signature, see {self.report}")
        if (not re.search(r"(?m)^Timestamp Server Signature verification: ok\s*$", result.stdout)
                or "Timestamp verified using:" not in result.stdout):
            raise ValueError(f"{path}: missing verified timestamp, see {self.report}")
        return result.stdout

    def verify_catalog(self, catalog, paths, root):
        report = self.verify(catalog)
        section = report.partition("Catalog members:\n")[2].partition("\nSignature Index:")[0]
        actual = []
        for block in re.split(r"\n[ \t]*\n", section.strip("\n")):
            fields = dict(line.strip().split(": ", 1) for line in block.splitlines() if ": " in line)
            if fields.get("Hash algorithm") != "SHA256":
                raise ValueError(f"{catalog}: expected a SHA-256 catalog member")
            actual.append((fields.get("File name", ""), fields.get("Message digest", "").lower()))
        expected = sorted((path.relative_to(root).as_posix(), sha256(path)) for path in paths)
        if sorted(actual) != expected:
            raise ValueError(f"{catalog}: the catalog does not bind the expected files")


def lab_identity(code_root):
    """The identity a lab-signed file carries: the disposable code certificate's."""
    text = subprocess.run(["openssl", "x509", "-in", code_root, "-outform", "DER"],
                          check=True, capture_output=True).stdout
    cert = signature_fields.certificate(signature_fields.parse(text))
    return (cert.organization, cert.common_name,
            signature_fields.field(cert.issuer, signature_fields.OID_ORGANIZATION),
            tuple(sorted(set(cert.usages))))


def production_identity(organization):
    """Accept a signer whose certificate names the expected organisation."""
    def expected(identity):
        return identity[0] == organization and signature_fields.OID_CODE_SIGNING in identity[3]
    return expected


class ProductionSigner(Signer):
    """Sign through the signing service's queue and inspect each signature's fields."""

    def __init__(self, queue, organization, report, *, wait=1800, poll=0.5):
        super().__init__(None, None, None, None, report)
        self.queue = queue
        self.expected = production_identity(organization)
        self.wait = wait
        self.poll = poll
        self.requests = 0

    def sign(self, paths):
        for start in range(0, len(paths), 48):
            batch = [str(path) for path in paths[start:start + 48]]
            self.requests += 1
            request = self.queue / f"{self.requests:05d}.request"
            partial = request.with_name(request.name + ".partial")
            partial.write_text(json.dumps(batch))
            partial.replace(request)
            result = request.with_suffix(".result")
            deadline = time.monotonic() + self.wait
            while not result.exists():
                if time.monotonic() > deadline:
                    raise ValueError(f"The signing service did not answer request {request.name}")
                time.sleep(self.poll)
            answer = json.loads(result.read_text())
            with self.report.open("a") as log:
                log.write(f"\nRequest {request.name}: {len(batch)} files\n{answer['output']}\n")
            if not answer["ok"]:
                raise ValueError(f"The signing service refused request {request.name}, see {self.report}")
            for path in batch:
                self.verify(Path(path))

    def verify(self, path):
        fields = signature_fields.read_file(Path(path))
        if not self.expected(fields.identity):
            raise ValueError(f"{path}: not signed by the expected organisation")
        if fields.kind == "program":
            # The Linux tool computes the PE digest; its chain verdict is not used.
            result = subprocess.run(["osslsigncode", "verify", "-in", path], stdout=subprocess.PIPE,
                                    stderr=subprocess.STDOUT, text=True, timeout=120)
            current = re.findall(r"(?m)^Current message digest\s*:\s*([0-9A-F]{64})\s*$", result.stdout)
            calculated = re.findall(r"(?m)^Calculated message digest\s*:\s*([0-9A-F]{64})\s*$", result.stdout)
            if current != [fields.embedded_digest.upper()] or calculated != current:
                raise ValueError(f"{path}: the file does not match its signed digest")
        with self.report.open("a") as log:
            log.write(f"{path}: SHA-256 {fields.kind} signature by the expected organisation, "
                      f"time stamp {fields.timestamp}, signed digest matches\n")
        return fields

    def verify_catalog(self, catalog, paths, root):
        fields = self.verify(catalog)
        expected = tuple(sorted((path.relative_to(root).as_posix(), sha256(path)) for path in paths))
        if fields.members != expected:
            raise ValueError(f"{catalog}: the catalog does not bind the expected files")


def sweep(paths, root, expected, report):
    """Refuse a release unless every signed file carries the one expected signer."""
    records = {}
    for path in paths:
        records[path.relative_to(root).as_posix()] = signature_fields.read_file(path)
    signature_fields.one_identity(records, expected)
    with report.open("w") as log:
        for name, fields in sorted(records.items()):
            log.write(f"{fields.timestamp}  {fields.kind}  {name}\n")
        log.write(f"{len(records)} signed files, one signer, every signature SHA-256 with an RFC 3161 time stamp\n")
    print(f"Signature sweep: {len(records)} signed files share the expected signer", flush=True)
    return records
