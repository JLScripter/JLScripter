"""Controlled transport only: never authenticates or contacts WhatsApp."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from threading import Thread

TOKEN='controlled-test-token-not-a-real-secret'

class Bridge:
    def __enter__(self):
        owner=self
        self.calls=[]
        self.state='criado'
        self.events=[]
        class Handler(BaseHTTPRequestHandler):
            def log_message(self,*args): pass
            def reply(self,status,data):
                raw=json.dumps(data).encode('utf8')
                self.send_response(status);self.send_header('Content-Type','application/json');self.send_header('Content-Length',str(len(raw)));self.end_headers();self.wfile.write(raw)
            def auth(self):
                if self.headers.get('Authorization')!='Bearer '+TOKEN:
                    self.reply(401,{'erro':'Token invalido'});return False
                return True
            def do_GET(self):
                if not self.auth():return
                from urllib.parse import urlparse,parse_qs
                cursor=int(parse_qs(urlparse(self.path).query).get('cursor',['0'])[0])
                self.reply(200,{'cursor':len(owner.events),'state':owner.state,'events':owner.events[cursor:]})
            def do_POST(self):
                if not self.auth():return
                body=json.loads(self.rfile.read(int(self.headers['Content-Length'])))
                owner.calls.append(body)
                method=body['method'];args=body['args'];target=body['target']
                if method=='connect' and body['session']=='auth-failure':
                    owner.state='falha_autenticacao'
                    entry={'id':len(owner.events)+1,'type':'authFailure','value':'AUTH_EVENT'}
                    owner.events.append(entry)
                    return self.reply(400,{'erro':'AUTH_REJECTED','state':owner.state,'event':entry})
                if method=='connect':
                    owner.state='conectado'
                    for kind,value in [('qr','controlled-qr'),('ready',{}),('message',{'kind':'message','data':{'id':'incoming','texto':'!ping','text':'!ping','numero':'5511999999999','minha':False}})]:
                        owner.events.append({'id':len(owner.events)+1,'type':kind,'value':value})
                    return self.reply(200,True)
                if method=='stop':owner.state='desconectado';return self.reply(200,True)
                if method in ['sendMessage','reply','sendImage','sendVideo','sendAudio','sendFile','sendLocation','sendContact','forward','edit','delete','react','removeReaction']:
                    return self.reply(200,{'kind':'message','data':{'id':'sent','texto':args[-1] if args else '', 'numero':'5511999999999','minha':True}})
                if method=='contact':return self.reply(200,{'kind':'contact','data':{'id':'5511999999999@s.whatsapp.net','nome':'Lucas','numero':'5511999999999','salvo':True,'bloqueado':False}})
                if method=='group':return self.reply(200,{'kind':'group','data':{'id':'123456789@g.us','nome':'Grupo','descricao':'Controlado','participantes':[]}})
                if method=='download':return self.reply(200,{'kind':'bytes','data':'AQID'})
                if method=='profile':return self.reply(200,{'name':'Controlled fixture'})
                if method=='photo':return self.reply(200,'https://example.invalid/photo')
                if method=='showQr':return self.reply(200,'QR_CONTROLADO')
                if method in ['block','unblock','typing','stopTyping','recording','stopRecording','exists','add','remove','promote','demote','leave']:return self.reply(200,True)
                self.reply(400,{'erro':f'Unsupported fixture operation {target}.{method}'})
        self.server=ThreadingHTTPServer(('127.0.0.1',0),Handler)
        self.thread=Thread(target=self.server.serve_forever,daemon=True);self.thread.start()
        self.url=f'http://127.0.0.1:{self.server.server_port}'
        return self
    def __exit__(self,*args):
        self.server.shutdown();self.server.server_close();self.thread.join()
