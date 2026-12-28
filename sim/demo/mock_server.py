"""Pretends to be Discord (and a few awkward web servers) on port 8099 for the simulator."""
import json,socket,threading,datetime as D
msgs=[]; conns=0
def add(a,t,mine=False,**k):
    msgs.append(dict(id=str(1000+len(msgs)),content=t,timestamp=(D.datetime(2026,12,28,13,20)+D.timedelta(minutes=len(msgs))).isoformat()+'+00:00',author=dict(id='9' if mine else '5',username=a,global_name=None if mine else a),mentions=[dict(id='5',username='mihai',global_name='Mihai')],attachments=[],embeds=[],**k))
add('Mihai','Is the test mux on air?'); add('Mihai','I get nothing on 11C'); add('m5puter','Yes, since noon 👍',True); add('Ioana','Reception is great in Bacău \u201ccentru\u201d <:dab:123456> 😂'); add('Ioana','<@5> can you check the ensemble label? It still says TEST and the slideshow is missing.')
def srv(c):
    global conns; conns+=1; f=c.makefile('rb')
    while True:
        l=f.readline()
        if not l: return
        m,p,_=l.decode().split(); h={}
        while (x:=f.readline().strip()): k,v=x.decode().split(':',1); h[k.lower()]=v.strip()
        body=f.read(int(h.get('content-length',0)))
        def out(b,extra='',st='200 OK',chunk=False):
            if isinstance(b,(dict,list)): b=json.dumps(b).encode()
            if chunk:
                c.sendall(f'HTTP/1.1 {st}\r\nTransfer-Encoding: chunked\r\n{extra}\r\n'.encode())
                for i in range(0,len(b),37): q=b[i:i+37]; c.sendall(b'%x;ext=1\r\n'%len(q)+q+b'\r\n')
                c.sendall(b'0\r\nTrailer: x\r\n\r\n')
            else: c.sendall(f'HTTP/1.1 {st}\r\nContent-Length: {len(b)}\r\n{extra}\r\n'.encode()+b)
        if p=='/plain': out(b'hello'*100)
        elif p=='/chunk': out(b'hello'*100,chunk=True)
        elif p=='/redir': out(b'x','Location: /chunk\r\n','302 Found')
        elif p=='/away': out(b'x','Location: http://localhost:8099/plain\r\n','302 Found')
        elif p=='/loop': out(b'x','Location: /loop\r\n','302 Found')
        elif p=='/404': out(b'nope',st='404 Not Found')
        elif p=='/short': c.sendall(b'HTTP/1.1 200 OK\r\nContent-Length: 500\r\n\r\nabc'); c.close(); return
        elif p=='/icy': c.sendall(b'ICY 200 OK\r\nicy-metaint:4\r\ncontent-type:audio/aacp\r\n\r\nAAAA\0BBBB'); c.close(); return
        elif p=='/hang': c.sendall(b'HTTP/1.1 200 OK\r\nContent-Length: 500\r\n\r\nabc'); import time; time.sleep(4); c.close(); return
        elif p=='/api/users/@me': out(dict(id='9',username='m5puter'),chunk=True)
        elif p=='/api/users/@me/guilds': out([dict(id='1',name='RODAB'),dict(id='2',name='London Romanian Radio')],chunk=True)
        elif p=='/api/guilds/1/channels': out([dict(id='11',name='engineering',type=0,position=2,permission_overwrites=[dict(id=str(i),allow='0') for i in range(50)]),dict(id='10',name='general',type=0,position=1),dict(id='12',name='Voice',type=2,position=0)],chunk=True)
        elif p=='/api/guilds/2/channels': out([dict(id='20',name='on-air',type=0,position=1),dict(id='21',name='news',type=5,position=2)],chunk=True)
        elif p.startswith('/api/channels/21/'): out(dict(message='Missing Access'),st='403 Forbidden')
        elif p.startswith('/api/channels/') and m=='POST':
            j=json.loads(body); print('POST',p,j,h['authorization'],flush=True); add('m5puter',j['content'],True); out(msgs[-1])
        elif p.startswith('/api/channels/'):
            r=msgs[::-1]
            if 'after=' in p: a=int(p.split('after=')[1]); r=[x for x in r if int(x['id'])>a]
            out(r[:30],chunk=True)
        else: out(b'?',st='404 Not Found')
s=socket.socket(); s.setsockopt(1,2,1); s.bind(('127.0.0.1',8099)); s.listen(20)
while True: c,_=s.accept(); threading.Thread(target=lambda c=c: srv(c),daemon=True).start(); print('conn',flush=True)
