# Creates the local certificates and src/certs.h. Neither is committed to Git.
#   python scripts/make_certs.py            first-time setup after cloning
#   python scripts/make_certs.py backend    add one more client certificate
import os, subprocess, sys

GIT_SSL = r"C:\Program Files\Git\usr\bin\openssl.exe"
SSL = GIT_SSL if os.path.exists(GIT_SSL) else "openssl"
C = "broker/certs"

def read(p):
    with open(p, encoding="utf-8") as f:
        return f.read()

def write(p, s):
    with open(p, "w", encoding="utf-8", newline="\n") as f:
        f.write(s)

def ssl(*args):
    subprocess.run([SSL] + list(args), check=True, capture_output=True)

def issue(file, cn, ext):
    ssl("req", "-newkey", "rsa:2048", "-nodes", "-subj", "/CN=" + cn,
        "-keyout", C + "/" + file + ".key", "-out", C + "/" + file + ".csr")
    write(C + "/ext.cnf", ext)
    ssl("x509", "-req", "-days", "365", "-in", C + "/" + file + ".csr", "-CA", C + "/ca.crt",
        "-CAkey", C + "/ca.key", "-CAcreateserial", "-extfile", C + "/ext.cnf",
        "-out", C + "/" + file + ".crt")

def client(name):
    issue(name, name, "extendedKeyUsage=clientAuth\n")

extra = sys.argv[1:]
if extra:
    if not os.path.exists(C + "/ca.key"):
        raise SystemExit("Run without a name first.")
    for name in extra:
        if os.path.exists(C + "/" + name + ".key"):
            raise SystemExit(name + " already has a certificate.")
        client(name)
    print("Added: " + ", ".join(extra) + ". Add matching rules to broker/acl.")
    raise SystemExit
if os.path.exists(C + "/ca.key"):
    raise SystemExit("Certificates already exist; not overwriting them.")

os.makedirs(C, exist_ok=True)
ssl("req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "365", "-subj", "/CN=SP19-CA",
    "-addext", "basicConstraints=critical,CA:TRUE", "-addext", "keyUsage=critical,keyCertSign,cRLSign",
    "-keyout", C + "/ca.key", "-out", C + "/ca.crt")
issue("server", "host.wokwi.internal",
      "subjectAltName=DNS:host.wokwi.internal,DNS:localhost\nextendedKeyUsage=serverAuth\n")
for node in ("in-z1-01", "out-z1-01", "monitor"):
    client(node)

# Embed each node's certificate in the firmware.
def pem(name):
    return 'R"PEM(' + read(C + "/" + name) + ')PEM"'

def block(node):
    return ("static const char AQ_CLIENT_CERT[] = %s;\nstatic const char AQ_CLIENT_KEY[] = %s;\n"
            % (pem(node + ".crt"), pem(node + ".key")))

write("src/certs.h",
      "#pragma once\n#define AQ_HAVE_CERTS 1\nstatic const char AQ_CA_CERT[] = " + pem("ca.crt") + ";\n"
      "#ifdef AQ_ROLE_INDOOR\n" + block("in-z1-01") + "#else\n" + block("out-z1-01") + "#endif\n")

print("Done: certificates and src/certs.h created.")
