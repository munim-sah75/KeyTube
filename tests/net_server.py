# HTTPS server for real_net_test: a small CA, a name for every host, gzip pages, redirects, stalls. argv: folder. Writes ca.pem, port.
import ssl,sys,socket,threading,gzip,datetime,re,time
from cryptography import x509
from cryptography.x509.oid import NameOID
from cryptography.hazmat.primitives import hashes,serialization
from cryptography.hazmat.primitives.asymmetric import ec
d=sys.argv[1]; now=datetime.datetime(2026,1,1); end=datetime.datetime(2035,1,1)
def key(): return ec.generate_private_key(ec.SECP256R1())
def pem(k): return k.private_bytes(serialization.Encoding.PEM,serialization.PrivateFormat.TraditionalOpenSSL,serialization.NoEncryption())
ck=key(); cn=x509.Name([x509.NameAttribute(NameOID.COMMON_NAME,"Test CA")])
ca=x509.CertificateBuilder().subject_name(cn).issuer_name(cn).public_key(ck.public_key()).serial_number(1).not_valid_before(now).not_valid_after(end).add_extension(x509.BasicConstraints(True,None),True).sign(ck,hashes.SHA256())
k=key(); names=[x509.DNSName(n) for n in ("www.youtube.com","s.youtube.com","*.googlevideo.com","i.ytimg.com")]
c=x509.CertificateBuilder().subject_name(x509.Name([x509.NameAttribute(NameOID.COMMON_NAME,"www.youtube.com")])).issuer_name(cn).public_key(k.public_key()).serial_number(2).not_valid_before(now).not_valid_after(end).add_extension(x509.SubjectAlternativeName(names),False).sign(ck,hashes.SHA256())
P=serialization.Encoding.PEM
open(d+"/ca.pem","wb").write(ca.public_bytes(P)); open(d+"/srv.pem","wb").write(c.public_bytes(P)+pem(k))
x=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); x.load_cert_chain(d+"/srv.pem"); x.maximum_version=ssl.TLSVersion.TLSv1_2
s=socket.socket(); s.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1); s.bind(("127.0.0.1",0)); s.listen(50); open(d+"/port","w").write(str(s.getsockname()[1]))
page=(b'{"home":"'+b'KeyTube '*90000+b'"}')
def serve(q):
    try:
        q=x.wrap_socket(q,server_side=True); f=q.makefile("rb")
        while 1:
            l=f.readline()
            if not l: return
            n=0; h={}
            while 1:
                e=f.readline().strip()
                if not e: break
                a,b=e.split(b":",1); h[a.lower()]=b.strip()
            if b"content-length" in h: f.read(int(h[b"content-length"]))
            u=l.split()[1].decode(); st="200 OK"; ex=""; b=b""
            if u.startswith("/mute"): time.sleep(20); return
            if u.startswith("/hang"): q.sendall(b"HTTP/1.1 200 OK\r\nContent-Length: 5000\r\n\r\n"+b"x"*1000); time.sleep(20); return
            if u.startswith("/close"): q.sendall(b"HTTP/1.1 200 OK\r\nContent-Length: 4\r\n\r\nBYE!"); time.sleep(.05); return
            if u.startswith("/moved"): st="302 Found"; ex="Location: https://rr7.googlevideo.com/videoplayback?size=70000\r\n"
            elif u.startswith("/missing"): st="404 Not Found"; b=b"no"
            elif "size=" in u: b=b"v"*int(re.search(r"size=(\d+)",u).group(1))
            else:
                b=page
                if b"gzip" in h.get(b"accept-encoding",b""): b=gzip.compress(b); ex="Content-Encoding: gzip\r\n"
            q.sendall(("HTTP/1.1 %s\r\n%sContent-Length: %d\r\n\r\n"%(st,ex,len(b))).encode()+b)
    except Exception as e: pass
while 1: threading.Thread(target=serve,args=(s.accept()[0],),daemon=True).start()
