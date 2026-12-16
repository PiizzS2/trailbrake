# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 Piizz
"""A janela do Trailbrake."""
import os
import signal
import subprocess
import sys
import time
from pathlib import Path

from PySide6.QtCore import (Property, QObject, QProcess, QSocketNotifier, QTimer, QTranslator,
                            QUrl, Signal, Slot)
from PySide6.QtGui import QAction, QFontDatabase, QIcon, QImageReader
from PySide6.QtNetwork import QLocalServer, QLocalSocket
from PySide6.QtQml import QQmlApplicationEngine
from PySide6.QtWidgets import QApplication, QMenu, QSystemTrayIcon

import evdev
from evdev import ecodes, ff

import nucleo
from nucleo import _

AQUI = Path(__file__).resolve().parent
AUTOSTART = Path(os.environ.get("XDG_CONFIG_HOME") or Path.home() / ".config") / "autostart/trailbrake.desktop"
REPARAR = "/usr/lib/trailbrake/repair"
MAX_BOTOES = 30
T_OBSERVAR = 5000       # ms para pisar um pedal, ao calibrar ou identificar
MEXEU = 0.05            # menos do que isto do curso do eixo é ruído

TESTES = {  # nome: (tipo, duração em ms); pouca força de propósito
    "esquerda": ("constante", 800), "direita": ("constante", 800),
    "vibrar": ("seno", 1200), "mola": ("mola", 5000), "amortecedor": ("amortecedor", 5000),
    "atrito": ("atrito", 5000),
}

EFEITO_FF = {"constante": ecodes.FF_CONSTANT, "vibracao": ecodes.FF_PERIODIC, "mola": ecodes.FF_SPRING,
             "amortecedor": ecodes.FF_DAMPER, "atrito": ecodes.FF_FRICTION}


class Tradutor(QTranslator):
    """Serve ao qsTr() do QML os mesmos textos que o _() serve ao Python."""

    def isEmpty(self):
        return False

    def translate(self, _contexto, texto, _nota=None, _n=-1):
        return nucleo.TRADUCAO.get(texto)


class Ponte(QObject):
    """Liga o QML ao volante. Tudo o que é mostrado vem daqui."""

    lingua = Signal()

    mudou = Signal()            # volante, perfil, jogos, sistema
    eixos = Signal()            # posição, a 60 Hz enquanto houver movimento
    aviso = Signal(str, bool)   # texto, é erro

    def __init__(self):
        super().__init__()
        self.config = nucleo.Config()
        self.volante = None
        self.motivo, self.motivo_usb = "nada", ""
        self._dev = None
        self._notif = None
        self._visivel = False
        self._erro_permissao = False
        self._angulo_hw = None
        self._combinar = 0
        self._escrito_em = 0.0
        self._jogo = ""
        self._antes_do_jogo = None
        self._jogos = []
        self._teste = ""
        self._teste_id = None
        self._reparacao = None
        self._codigos = []          # botões, pela ordem do kernel
        self._ff = set()            # efeitos que o driver aceita
        self._peds = {}             # evento -> (Pedaleira, dispositivo aberto, aviso de leitura)
        self._ped_estado = None
        self._observa = None        # (tipo, pedal, {(evento, eixo): [mínimo, máximo, início, fim]})
        self._instalados = {}
        self._ver_instalados()
        self._parado()

        self._t_eixos = QTimer(self, interval=16, singleShot=True, timeout=self.eixos.emit)
        self._t_gravar = QTimer(self, interval=600, singleShot=True, timeout=self._gravar)
        self._t_aplicar = QTimer(self, interval=40, singleShot=True, timeout=self._aplicar)
        self._t_teste = QTimer(self, singleShot=True, timeout=self.pararTeste)
        self._t_observar = QTimer(self, interval=T_OBSERVAR, singleShot=True, timeout=self._observado)
        self._t_centrar = QTimer(self, interval=1500, singleShot=True, timeout=self._centrado)
        self._t_vigia = QTimer(self, interval=1000, timeout=self._vigiar)
        self._t_vigia.start()
        self._voltas = 0
        self.lerJogos()
        self._vigiar()

    # ------------------------------------------------------------ ligação

    def _parado(self):
        self._x = 0.5
        self._pedais = {p: 0.0 for p in nucleo.PEDAIS}
        self._picos = {p: 0.0 for p in nucleo.PEDAIS}
        self._botoes = [False] * len(self._codigos)
        self._hat = [0, 0]

    def _vigiar(self):
        if self.volante and not (os.path.exists(self.volante.sysfs) and
                                 os.path.exists(self.volante.evento)):
            self._desligado()
        if not self.volante:
            v = nucleo.procurar_volante()
            if v and not v.pode_escrever() and self._voltas < 5:
                self._voltas += 1       # o udev ainda está a dar permissões
            elif v:
                self._ligado(v)
            else:
                self._voltas = 0
                motivo = nucleo.estado_usb()
                if motivo != (self.motivo, self.motivo_usb):
                    self.motivo, self.motivo_usb = motivo
                    self.mudou.emit()
        else:
            self._ver_angulo()
        self._ver_pedaleiras()
        self._ver_jogo()

    def _ligado(self, v):
        self.volante = v
        self._voltas = 0
        self._erro_permissao = not v.pode_escrever()
        self._aplicar()
        self._abrir()
        if not self._dev:               # janela fechada: calibrar e largar
            self._abrir(forcar=True)
            self._fechar()
        self.mudou.emit()

    def _desligado(self):
        self._fechar_volante()
        self.volante = None
        self._angulo_hw = None
        self._parado()
        self.motivo, self.motivo_usb = nucleo.estado_usb()
        self._reler()
        self.eixos.emit()
        self.mudou.emit()

    def _ver_pedaleiras(self, todas=False):
        """Abre as pedaleiras que interessam. Com todas=True, qualquer joystick,
        para descobrir de onde vem um pedal que ainda não se conhece."""
        presentes = {p.evento: p for p in nucleo.procurar_pedaleiras()
                     if todas or self._observa or p.interessa(self.config)}
        for evento in [e for e in self._peds if e not in presentes]:
            self._largar(evento)
        for evento, p in presentes.items():
            if evento in self._peds:
                continue
            try:
                dev = evdev.InputDevice(evento)
                p.calibrar(dev.fd, self.config)
            except OSError:
                continue        # sem permissão (ainda): tenta-se daqui a um segundo
            notif = None
            if self._visivel:
                notif = QSocketNotifier(dev.fd, QSocketNotifier.Type.Read, self)
                # O sinal traz argumentos a mais; *_ come-os todos
                notif.activated.connect(lambda *_, e=evento: self._ler_pedaleira(e))
            self._peds[evento] = (p, dev, notif)
            if not self._visivel:
                dev.close()     # ficou calibrada; com a janela fechada não se lê
        estado = tuple(sorted(self._peds))
        if estado != self._ped_estado:
            self._ped_estado = estado
            self._reler()
            self.eixos.emit()
            self.mudou.emit()

    def _largar(self, evento):
        _p, dev, notif = self._peds.pop(evento)
        if notif:
            notif.setEnabled(False)
            notif.deleteLater()
        try:
            dev.close()
        except OSError:
            pass

    def _ler_pedaleira(self, evento):
        if evento not in self._peds:
            return
        p, dev, _n = self._peds[evento]
        try:
            for e in dev.read():
                if e.type == ecodes.EV_ABS:
                    self._eixo_pedal(p, e.code, e.value)
                elif e.type == ecodes.EV_SYN and e.code == ecodes.SYN_DROPPED:
                    self._reler()
        except BlockingIOError:
            return
        except OSError:
            self._largar(evento)
            self._reler()
        if not self._t_eixos.isActive():
            self._t_eixos.start()

    def _abrir(self, forcar=False):
        """O eixo só é lido com a janela à vista: no tabuleiro não gasta nada."""
        if self._dev or not self.volante or not (self._visivel or forcar):
            return
        try:
            self._dev = evdev.InputDevice(self.volante.evento)
            self._codigos = [c for c in self._dev.capabilities().get(ecodes.EV_KEY, [])
                             if c >= ecodes.BTN_MISC][:MAX_BOTOES]
            self._botoes = [False] * len(self._codigos)
            self._ff = set(self._dev.capabilities().get(ecodes.EV_FF, []))
            self.volante.calibrar(self._dev.fd, self.config)
        except OSError as e:
            self._dev = None
            self.aviso.emit(_("Could not read the wheel: {}").format(e.strerror), True)
            return
        self._reler()
        self._notif = QSocketNotifier(self._dev.fd, QSocketNotifier.Type.Read, self)
        self._notif.activated.connect(self._ler)
        self.eixos.emit()

    def _fechar(self):
        self._t_observar.stop()
        self._observa = None
        for evento in list(self._peds):
            self._largar(evento)
        self._ped_estado = None
        self._fechar_volante()

    def _fechar_volante(self):
        self.pararTeste()
        if self._notif:
            self._notif.setEnabled(False)
            self._notif.deleteLater()
            self._notif = None
        if self._dev:
            try:
                self._dev.close()
            except OSError:
                pass
            self._dev = None

    def visivel(self, sim):
        if sim == self._visivel:
            return
        self._visivel = sim
        self._fechar()          # as pedaleiras calibradas às escuras reabrem-se a ler
        if sim:
            self._abrir()
            self._picos = {p: 0.0 for p in nucleo.PEDAIS}
        self._ver_pedaleiras()

    def _ler(self):
        try:
            for e in self._dev.read():
                if e.type == ecodes.EV_ABS:
                    self._eixo(e.code, e.value)
                elif e.type == ecodes.EV_KEY:
                    if e.code in self._codigos:
                        self._botoes[self._codigos.index(e.code)] = bool(e.value)
                elif e.type == ecodes.EV_SYN and e.code == ecodes.SYN_DROPPED:
                    self._reler()       # o kernel descartou eventos por atraso nosso
        except BlockingIOError:
            return
        except OSError:
            self._desligado()
            return
        if not self._t_eixos.isActive():
            self._t_eixos.start()

    def _eixo(self, codigo, valor):
        if codigo == ecodes.ABS_X:
            minimo, maximo = self.volante.fabrica.get(codigo, (0, 65535))
            self._x = (valor - minimo) / ((maximo - minimo) or 1)
        elif codigo in (ecodes.ABS_HAT0X, ecodes.ABS_HAT0Y):
            self._hat[codigo - ecodes.ABS_HAT0X] = valor
        else:
            self._eixo_pedal(self.volante, codigo, valor)

    def _fonte(self, pedal):
        """De onde vem este pedal: uma pedaleira USB identificada, ou o volante."""
        for p, _dev, _n in self._peds.values():
            if self.config.eixo_pedal(p.usb_id, pedal):
                return p
        return self.volante

    def _dispositivo(self, fonte):
        return self._dev if fonte is self.volante else self._peds[fonte.evento][1]

    def _eixo_pedal(self, fonte, codigo, valor):
        if self._observa and (fonte.evento, codigo) in self._observa[2]:
            visto = self._observa[2][fonte.evento, codigo]
            minimo, maximo = fonte.fabrica[codigo]
            if visto == [0, 0, 0, 0] and valor > (minimo + maximo) / 2:
                # O kernel diz 0 até chegar o primeiro valor. Um pedal que em
                # repouso está em cima parecia ter sido pisado a fundo
                visto[:] = [valor] * 4
            visto[:] = min(visto[0], valor), max(visto[1], valor), visto[2], valor
        for pedal in nucleo.PEDAIS:
            if self._fonte(pedal) is not fonte:
                continue
            p = fonte.pedal(self.config, pedal)
            if p and p[0] == codigo:
                self._pedal(fonte, pedal, valor)

    def _outro(self):
        """O pedal que está a dividir o eixo com o acelerador, se houver."""
        if not self.volante or not self.volante.tem_combinar() or \
                self._fonte("acelerador") is not self.volante:
            return None
        return nucleo.COMBINADO.get(self.config.perfil()["combinar"])

    def _pedal(self, fonte, pedal, valor):
        outro = self._outro() if fonte is self.volante else None
        if outro and pedal == "acelerador":
            # Eixo partilhado: centro em repouso, um pedal para cada lado
            minimo, maximo = sorted(fonte.pedal(self.config, pedal)[1:])
            meio = (minimo + maximo - 1) / 2 or 1
            self._pedais["acelerador"] = nucleo.limitar((meio - valor) / meio, 0.0, 1.0)
            if self._fonte(outro) is fonte:
                self._pedais[outro] = nucleo.limitar((valor - meio) / meio, 0.0, 1.0)
        elif pedal != outro:
            solto, fundo = self.config.curso(fonte.usb_id, pedal, fonte.pedal(self.config, pedal)[1:])
            curso = (valor - solto) / ((fundo - solto) or 1)
            self._pedais[pedal] = nucleo.limitar(curso, 0.0, 1.0)
            # Sem o teto de 100%: num load cell mostra se se carrega demais
            self._picos[pedal] = max(self._picos[pedal], curso)

    def _reler(self):
        """Estado atual de tudo, sem esperar que alguma coisa se mexa."""
        fontes = [(p, dev, p.fabrica) for p, dev, notif in self._peds.values() if notif]
        if self._dev:
            fontes.append((self.volante, self._dev, self.volante.fabrica))
        try:
            for fonte, dev, eixos in fontes:
                for codigo in eixos:
                    valor = dev.absinfo(codigo).value
                    if fonte is self.volante:
                        self._eixo(codigo, valor)
                    else:
                        self._eixo_pedal(fonte, codigo, valor)
            if self._dev:
                premidos = set(self._dev.active_keys())
                self._botoes = [c in premidos for c in self._codigos]
        except OSError:
            pass        # desligado a meio; o vigia trata disso

    def _recalibrar(self):
        try:
            if self._dev:
                self.volante.calibrar(self._dev.fd, self.config)
            for p, dev, notif in self._peds.values():
                if notif:
                    p.calibrar(dev.fd, self.config)
        except OSError as e:
            self.aviso.emit(_("Could not calibrate: {}").format(e.strerror), True)
        self._pedais = {p: 0.0 for p in nucleo.PEDAIS}
        self._reler()       # um pedal pode ter acabado de mudar de eixo
        self.eixos.emit()

    # ------------------------------------------------------------- ajustes

    def _aplicar(self):
        if not self.volante:
            return
        try:
            self.volante.aplicar(self.config.perfil())
            self._erro_permissao = False
        except PermissionError:
            self._erro_permissao = True
        except OSError:
            return      # desligado a meio; o vigia trata disso
        self._escrito_em = time.monotonic()
        self._angulo_hw = self.volante.angulo()
        if self.config.perfil()["combinar"] != self._combinar:
            self._combinar = self.config.perfil()["combinar"]
            self._recalibrar()

    def _gravar(self):
        try:
            self.config.gravar()
        except OSError as e:
            self.aviso.emit(_("Could not save the settings: {}").format(e.strerror), True)

    def _ver_angulo(self):
        """O ângulo também muda nos botões do volante: o perfil acompanha."""
        if time.monotonic() - self._escrito_em < 1.5 or self._t_aplicar.isActive():
            return
        hw = self.volante.angulo()
        if hw and hw != self._angulo_hw:
            self._angulo_hw = hw
            self.config.perfil()["angulo"] = nucleo.limitar(hw, self.volante.min, self.volante.max)
            self._t_gravar.start()
            self.mudou.emit()

    @Slot(str, float)
    def ajustar(self, chave, valor):
        p = self.config.perfil()
        if chave not in (*nucleo.PADRAO, *nucleo.EFEITOS) or p.get(chave) == round(valor):
            return
        p[chave] = round(valor)
        self.config.dados["perfis"][self.config.ativo] = self.config.validar(p)
        if not self._t_aplicar.isActive():
            self._t_aplicar.start()
        self._t_gravar.start()
        self.mudou.emit()

    # -------------------------------------------------------------- pedais

    def _guardar(self, fonte, pedal, **mudancas):
        """Muda a calibração de um pedal e põe-na logo a valer."""
        dados = self.config.dados["pedais"].setdefault(fonte.usb_id, {})
        p = fonte.pedal(self.config, pedal)
        if p:
            # Os limites de origem ao lado, para se poder sempre repor
            dados.setdefault("fabrica", {})[str(p[0])] = list(fonte.fabrica[p[0]])
        if "limites" in mudancas:
            if mudancas["limites"]:
                dados[pedal] = list(mudancas["limites"])
            else:
                dados.pop(pedal, None)
        if "folga" in mudancas:
            dados.setdefault("folga", {})[pedal] = mudancas["folga"]
        self._picos[pedal] = 0.0
        self._recalibrar()
        self._t_gravar.start()
        self.mudou.emit()

    @Slot(str, float)
    def folga(self, pedal, valor):
        fonte = self._fonte(pedal)
        if fonte and pedal in nucleo.PEDAIS:
            self._guardar(fonte, pedal, folga=int(nucleo.limitar(valor, 0, nucleo.FOLGA_MAX)))

    @Slot(str)
    def reporPedal(self, pedal):
        """De volta à origem: sem calibração, sem folga e no eixo de fábrica."""
        fonte = self._fonte(pedal)
        if not fonte:
            return
        self._guardar(fonte, pedal, limites=None, folga=0)
        self.config.dados["eixos"].get(fonte.usb_id, {}).pop(pedal, None)
        self._recalibrar()
        self.mudou.emit()

    @Slot(str, str)
    def observar(self, tipo, pedal):
        """Durante 5 segundos vê o que se mexe. "calibrar" mede o pedal entre solto
        e pisado; "identificar" procura em que eixo, e de que dispositivo, ele está."""
        if self._observa or pedal not in nucleo.PEDAIS:
            return
        if tipo == "identificar":
            self._ver_pedaleiras(todas=True)
            fontes = [(p, dev) for p, dev, notif in self._peds.values() if notif]
            if self._dev and not self._outro():
                fontes.append((self.volante, self._dev))
            alvos = [(f, dev, c) for f, dev in fontes for c in f.eixos_de_pedal()
                     if f is not self.volante or c != ecodes.ABS_X]
        else:
            fonte = self._fonte(pedal)
            p = fonte.pedal(self.config, pedal) if fonte else None
            alvos = [(fonte, self._dispositivo(fonte), p[0])] if p and self._dispositivo(fonte) else []
        vistos = {}
        try:
            for f, dev, c in alvos:
                v = dev.absinfo(c).value
                vistos[f.evento, c] = [v] * 4
        except OSError:
            return
        if not vistos:
            self.aviso.emit(_("No pedals found."), True)
            return
        self._observa = (tipo, pedal, vistos)
        self._t_observar.start()
        self.mudou.emit()

    def _observado(self):
        tipo, pedal, vistos = self._observa
        self._observa = None
        objetos = {p.evento: p for p, _d, _n in self._peds.values()}
        if self.volante:
            objetos[self.volante.evento] = self.volante
        melhor, mexeu = None, MEXEU
        for (evento, c), (menor, maior, _i, _f) in vistos.items():
            if evento in objetos:
                minimo, maximo = objetos[evento].fabrica[c]
                if (maior - menor) / (maximo - minimo) > mexeu:
                    melhor, mexeu = (evento, c), (maior - menor) / (maximo - minimo)
        if not melhor:
            self.aviso.emit(_("I did not see the pedal move. Press it and let go within the 5 seconds."), True)
            self._ver_pedaleiras()
            self.mudou.emit()
            return
        fonte, codigo = objetos[melhor[0]], melhor[1]
        menor, maior, inicio, fim = vistos[melhor]
        if tipo == "identificar":
            # Um pedal vem de um sítio só
            for outro in objetos.values():
                self.config.dados["eixos"].get(outro.usb_id, {}).pop(pedal, None)
            # O sentido vê-se por onde o pedal estava antes de ser pisado. No fim
            # pode ainda lá estar o pé; só serve se no início já estivesse a meio
            repouso = inicio if abs((inicio - menor) / (maior - menor) - 0.5) > 0.25 else fim
            self.config.dados["eixos"].setdefault(fonte.usb_id, {})[pedal] = \
                [codigo, maior - repouso < repouso - menor]
            self._guardar(fonte, pedal, limites=None)
            self.aviso.emit(_("Pedal identified: {}. Now calibrate it.").format(fonte.nome), False)
        else:
            _c, solto, fundo = fonte.pedal(self.config, pedal)
            cima = solto > fundo
            alto, baixo = (maior, menor) if cima else (menor, maior)
            # 1% para o tremor em repouso, 2% para os 100% serem fáceis de repetir
            passo = baixo - alto
            self._guardar(fonte, pedal, limites=(round(alto + passo * 0.01), round(baixo - passo * 0.02)))
            self.aviso.emit(_("Pedal calibrated."), False)
        self._ver_pedaleiras()
        self.mudou.emit()

    # --------------------------------------------------------------- testes

    @Slot()
    def centrar(self):
        """Puxa o volante ao centro durante um instante."""
        self.pararTeste()
        if not self.volante or self._jogo or self._t_centrar.isActive():
            return
        try:
            self.volante.centrar()
        except OSError as e:
            self.aviso.emit(_("Could not center: {}").format(e.strerror), True)
            return
        self._t_centrar.start()
        self.mudou.emit()

    def _centrado(self):
        self._aplicar()
        self.mudou.emit()

    @Slot(str)
    def testar(self, nome):
        self.pararTeste()
        if not self._dev or nome not in TESTES:
            return
        tipo, ms = TESTES[nome]
        duracao = ff.Replay(ms, 0)
        envelope = ff.Envelope(0, 0, 0, 0)
        if tipo == "constante":
            forca = 0x2800 if nome == "esquerda" else -0x2800
            efeito = ff.Effect(ecodes.FF_CONSTANT, -1, 0x4000, ff.Trigger(0, 0), duracao,
                               ff.EffectType(ff_constant_effect=ff.Constant(forca, envelope)))
        elif tipo == "seno":
            onda = ff.Periodic(ecodes.FF_SINE, 160, 0x1800, 0, 0, envelope, 0, None)
            efeito = ff.Effect(ecodes.FF_PERIODIC, -1, 0x4000, ff.Trigger(0, 0), duracao,
                               ff.EffectType(ff_periodic_effect=onda))
        else:
            c = ff.Condition(0xffff, 0xffff, 0x5000, 0x5000, 0, 0)
            codigo = {"mola": ecodes.FF_SPRING, "amortecedor": ecodes.FF_DAMPER,
                      "atrito": ecodes.FF_FRICTION}[tipo]
            efeito = ff.Effect(codigo, -1, 0,
                               ff.Trigger(0, 0), duracao,
                               ff.EffectType(ff_condition_effect=(ff.Condition * 2)(c, c)))
        try:
            self._teste_id = self._dev.upload_effect(efeito)
            self._dev.write(ecodes.EV_FF, self._teste_id, 1)
        except OSError as e:
            self.aviso.emit(_("The wheel refused the test: {}").format(e.strerror), True)
            return
        self._teste = nome
        self._t_teste.start(ms)
        self.mudou.emit()

    @Slot()
    def pararTeste(self):
        if self._teste_id is not None and self._dev:
            try:
                self._dev.erase_effect(self._teste_id)
            except OSError:
                pass
        self._teste_id = None
        if self._teste:
            self._teste = ""
            self.mudou.emit()

    # ---------------------------------------------------------------- jogos

    @Slot()
    def lerJogos(self):
        self._jogos = nucleo.jogos_steam()
        self.mudou.emit()

    def _ver_jogo(self):
        jogo = nucleo.jogo_a_correr() or ""
        if jogo == self._jogo:
            return
        self._jogo = jogo
        if jogo:
            self.pararTeste()
            if self.config.dados["auto"] and jogo in self.config.dados["perfis"]:
                if self._antes_do_jogo is None:
                    self._antes_do_jogo = self.config.ativo
                self.ativar(jogo)
        elif self._antes_do_jogo is not None:
            antes, self._antes_do_jogo = self._antes_do_jogo, None
            self.ativar(antes if antes in self.config.dados["perfis"] else nucleo.GERAL)
        if not jogo and self._dev:
            # O jogo pode ter baixado a força e nós ainda temos o volante aberto
            try:
                self._dev.write(ecodes.EV_FF, ecodes.FF_GAIN, 0xffff)
            except OSError:
                pass
        self.mudou.emit()

    def _nome_perfil(self, ident):
        if ident == nucleo.GERAL:
            return _("General")
        for j in self._jogos:
            if j["id"] == ident:
                return j["nome"]
        return self.config.dados["perfis"].get(ident, {}).get("nome", _("Game {}").format(ident))

    @Slot(str)
    def ativar(self, ident):
        if ident not in self.config.dados["perfis"]:
            return
        self.config.dados["ativo"] = ident
        self._aplicar()
        self._t_gravar.start()
        self.mudou.emit()

    @Slot(str)
    def criarPerfil(self, ident):
        perfis = self.config.dados["perfis"]
        if ident not in perfis:
            perfis[ident] = {**self.config.perfil(nucleo.GERAL), "nome": self._nome_perfil(ident)}
        self.ativar(ident)

    @Slot(str)
    def apagarPerfil(self, ident):
        if ident == nucleo.GERAL:
            return
        if self._antes_do_jogo == ident:
            self._antes_do_jogo = nucleo.GERAL
        if self.config.ativo == ident:
            self.ativar(nucleo.GERAL)
        self.config.dados["perfis"].pop(ident, None)
        self._t_gravar.start()
        self.mudou.emit()

    @Slot(str)
    def jogar(self, ident):
        if not ident.isdigit():
            return
        if ident in self.config.dados["perfis"]:
            self.ativar(ident)
        if not QProcess.startDetached("xdg-open", [f"steam://rungameid/{ident}"])[0]:
            self.aviso.emit(_("Could not open Steam."), True)

    # -------------------------------------------------------------- sistema

    @Slot(str, bool)
    def opcao(self, nome, valor):
        if nome == "arranque":
            try:
                if valor:
                    AUTOSTART.parent.mkdir(parents=True, exist_ok=True)
                    AUTOSTART.write_text("[Desktop Entry]\nType=Application\nName=Trailbrake\n"
                                         "Exec=trailbrake --tray\nIcon=trailbrake\n", "utf-8")
                else:
                    AUTOSTART.unlink(missing_ok=True)
            except OSError as e:
                self.aviso.emit(_("Could not change the start-up option: {}").format(e.strerror), True)
        elif nome in ("auto", "tabuleiro"):
            self.config.dados[nome] = valor
            self._t_gravar.start()
        self.mudou.emit()

    @Slot(str)
    def mudarLingua(self, codigo):
        nucleo.usar_lingua(codigo)
        self.config.dados["lingua"] = nucleo.LINGUA
        self._t_gravar.start()
        self.lingua.emit()
        self.mudou.emit()

    def _ver_instalados(self):
        self._instalados = {k: nucleo.driver_instalado(k) for k in nucleo.DRIVERS}

    @Slot()
    def reparar(self):
        self._correr_reparar([])

    @Slot(str, bool)
    def driver(self, chave, instalar):
        if chave in nucleo.DRIVERS:
            self._correr_reparar(["install" if instalar else "remove", chave])

    def _correr_reparar(self, argumentos):
        if self._reparacao:
            return
        self._fechar()      # há drivers que trocam o módulo que está em uso
        p = QProcess(self)
        p.setProcessChannelMode(QProcess.ProcessChannelMode.MergedChannels)
        p.finished.connect(self._reparado)
        p.errorOccurred.connect(lambda _e: self._reparado(127))
        self._reparacao = p
        self.mudou.emit()
        self.eixos.emit()
        p.start("pkexec", [REPARAR, *(["--pt"] if nucleo.LINGUA == "pt" else []), *argumentos])

    def _reparado(self, codigo, _estado=None):
        p, self._reparacao = self._reparacao, None
        if not p:
            return
        saida = bytes(p.readAll()).decode("utf-8", "replace").strip().splitlines()
        p.deleteLater()
        self._ver_instalados()
        if self._visivel:
            self._abrir()
        if codigo == 0:
            self.aviso.emit(_("Done. If the wheel does not show up, unplug the USB cable and plug it in again."), False)
        elif codigo == 126:
            self.aviso.emit(_("Cancelled."), False)
        else:
            self.aviso.emit(_("It did not work: {}").format(saida[-1] if saida else _("pkexec did not start")), True)
        self.mudou.emit()

    @Slot()
    def copiarDiagnostico(self):
        try:
            r = subprocess.run(["trailbrake-diag"], capture_output=True, text=True, timeout=15)
        except (OSError, subprocess.TimeoutExpired) as e:
            self.aviso.emit(_("Could not run the diagnostics: {}").format(e), True)
            return
        QApplication.clipboard().setText(r.stdout)
        self.aviso.emit(_("Diagnostics copied. Paste them wherever you need."), False)

    # ---------------------------------------------------------- propriedades

    @Property("QVariantMap", notify=eixos)
    def posicao(self):
        angulo = self._angulo_hw or (self.volante.max if self.volante else 900)
        return {"x": self._x, "graus": (self._x - 0.5) * angulo, "metade": angulo / 2,
                **self._pedais, "picos": dict(self._picos), "botoes": list(self._botoes), "hatX": self._hat[0], "hatY": self._hat[1]}

    @Property("QVariantMap", notify=mudou)
    def estado(self):
        v = self.volante
        p = self.config.perfil()
        maximo = v.max if v else 900
        calibrados, existem, folgas, fontes, livres = {}, {}, {}, {}, {}
        outro = self._outro()
        for nome in nucleo.PEDAIS:
            f = self._fonte(nome)
            existem[nome] = bool(f and f.pedal(self.config, nome))
            calibrados[nome] = bool(f and self.config.limites_pedal(f.usb_id, nome))
            folgas[nome] = self.config.folga(f.usb_id, nome) if f else 0
            fontes[nome] = f.nome if f and existem[nome] else ""
            livres[nome] = existem[nome] and not (outro and f is v and nome in ("acelerador", outro))
        pedaleiras = [p for p, _d, _n in self._peds.values()]
        por_identificar = [p.nome for p in pedaleiras if not self.config.dados["eixos"].get(p.usb_id)]
        # Driver que falta, ou que faria melhor do que o do kernel
        falta = nucleo.VOLANTES[self.motivo_usb]["driver"] if self.motivo == "sem_driver" else None
        ideal = v.info["driver"] if v else None
        sugerido = ideal if ideal in nucleo.DRIVERS and nucleo.DRIVERS[ideal].get("melhora") \
            and not self._instalados[ideal] and not v.tem("spring_level") else ""
        return {
            "ligado": bool(v), "nome": v.nome if v else "", "firmware": v.firmware if v else "",
            "motivo": self.motivo, "permissao": not self._erro_permissao, "max": maximo,
            "min": v.min if v else 270,
            "nomeFalta": nucleo.VOLANTES[self.motivo_usb]["nome"] if falta is not None else "",
            "driverFalta": falta if falta in nucleo.DRIVERS and not self._instalados[falta] else "",
            "driver": v.driver if v else "", "sugerido": sugerido,
            "modulos": nucleo.modulos_carregados(),
            "angulo": nucleo.limitar(p["angulo"], v.min if v else 0, maximo),
            "forca": p["forca"], "centragem": p["centragem"], "combinar": p["combinar"],
            **{k: (v.efeito(p, k) if v.tem_efeito(k) else 100) if v else p.get(k, 100)
               for k in nucleo.EFEITOS},
            "temEfeito": {k: bool(not v or v.tem_efeito(k)) for k in nucleo.EFEITOS},
            "temTeste": {k: not v or c in self._ff for k, c in EFEITO_FF.items()},
            "temAngulo": bool(not v or v.tem_angulo()), "temCombinar": bool(not v or v.tem_combinar()),
            "aCentrar": self._t_centrar.isActive(), "nBotoes": len(self._codigos) if v else 13,
            "pedais": existem, "folgas": folgas, "fontes": fontes, "livres": livres,
            "pedaisLigados": bool(v or pedaleiras), "porIdentificar": ", ".join(por_identificar),
            "observa": self._observa[0] if self._observa else "",
            "observaPedal": self._observa[1] if self._observa else "",
            "perfil": self.config.ativo, "perfilNome": self._nome_perfil(self.config.ativo),
            "jogo": self._jogo, "jogoNome": self._nome_perfil(self._jogo) if self._jogo else "",
            "calibrados": calibrados,
            "teste": self._teste, "reparar": bool(self._reparacao),
            "auto": self.config.dados["auto"], "tabuleiro": self.config.dados["tabuleiro"],
            "arranque": AUTOSTART.exists(), "lingua": nucleo.LINGUA,
            "linguas": [{"codigo": c, "nome": n} for c, n in nucleo.linguas()], "versao": nucleo.VERSAO, "kernel": os.uname().release,
        }

    @Property("QVariantList", notify=mudou)
    def drivers(self):
        return [{"chave": k, "volantes": _(d["volantes"]), "instalado": self._instalados[k],
                 "melhora": bool(d.get("melhora"))} for k, d in nucleo.DRIVERS.items()]

    @Property("QVariantList", notify=mudou)
    def jogos(self):
        perfis = self.config.dados["perfis"]
        lista = [dict(j) for j in self._jogos]
        conhecidos = {j["id"] for j in lista}
        # Perfis de jogos entretanto desinstalados continuam à vista, para se poderem apagar
        for ident, p in perfis.items():
            if ident != nucleo.GERAL and ident not in conhecidos:
                lista.append({"id": ident, "nome": p.get("nome", _("Game {}").format(ident)), "capa": "",
                              "corridas": True, "ausente": True})
        for j in lista:
            p = perfis.get(j["id"])
            j["perfil"] = bool(p)
            j["ajustes"] = f"{p['angulo']}°  ·  {p['forca']}%" if p else ""
            j["ativo"] = j["id"] == self.config.ativo
            j["aCorrer"] = j["id"] == self._jogo
            j["ausente"] = j.get("ausente", False)
            j["capa"] = QUrl.fromLocalFile(j["capa"]).toString() if j["capa"] else ""
        return lista


def outra_janela():
    """Se já estiver aberto, pede-lhe para aparecer."""
    s = QLocalSocket()
    s.connectToServer(f"trailbrake-{os.getuid()}")
    if not s.waitForConnected(300):
        return False
    s.write(b"abrir")
    s.waitForBytesWritten(300)
    return True


def main(argumentos):
    app = QApplication([sys.argv[0]])
    app.setApplicationName("trailbrake")
    app.setApplicationDisplayName("Trailbrake")
    app.setDesktopFileName("trailbrake")
    app.setWindowIcon(QIcon(str(AQUI / "arte/trailbrake.svg")))
    app.setQuitOnLastWindowClosed(False)
    signal.signal(signal.SIGINT, signal.SIG_DFL)

    verificar = "--check" in argumentos
    if not verificar and outra_janela():
        return 0
    servidor = QLocalServer()
    if not verificar:
        QLocalServer.removeServer(f"trailbrake-{os.getuid()}")
        servidor.setSocketOptions(QLocalServer.SocketOption.UserAccessOption)
        servidor.listen(f"trailbrake-{os.getuid()}")

    for f in sorted((AQUI / "fontes").glob("*.ttf")):
        QFontDatabase.addApplicationFont(str(f))

    tradutor = Tradutor()
    app.installTranslator(tradutor)
    ponte = Ponte()
    motor = QQmlApplicationEngine()
    motor.rootContext().setContextProperty("ponte", ponte)
    motor.rootContext().setContextProperty("arte", QUrl.fromLocalFile(str(AQUI / "arte") + "/"))
    motor.load(QUrl.fromLocalFile(str(AQUI / "qml/Janela.qml")))
    if not motor.rootObjects():
        return 1
    if verificar:
        falta = not QImageReader(str(AQUI / "arte/volante.svg")).canRead()
        if falta:
            print(_("Qt's SVG plugin is missing"), file=sys.stderr)
        del motor
        return int(falta)
    janela = motor.rootObjects()[0]

    def mostrar():
        janela.show()
        janela.raise_()
        janela.requestActivate()

    def sair():
        ponte._t_gravar.stop()
        ponte._gravar()
        ponte._fechar()
        app.quit()

    tem_tabuleiro = QSystemTrayIcon.isSystemTrayAvailable()
    menu = QMenu()
    abrir = QAction(_("Open"), menu)
    abrir.triggered.connect(mostrar)
    fechar = QAction(_("Quit"), menu)
    ponte.lingua.connect(lambda: (motor.retranslate(), abrir.setText(_("Open")), fechar.setText(_("Quit"))))
    fechar.triggered.connect(sair)
    menu.addActions([abrir, fechar])
    icone = QSystemTrayIcon(app.windowIcon(), app)
    icone.setToolTip("Trailbrake")
    icone.setContextMenu(menu)
    icone.activated.connect(lambda r: mostrar() if r == QSystemTrayIcon.ActivationReason.Trigger else None)
    if tem_tabuleiro:
        icone.show()

    def visibilidade():
        ponte.visivel(janela.isVisible())
        if not janela.isVisible() and not (tem_tabuleiro and ponte.config.dados["tabuleiro"]):
            sair()

    janela.visibleChanged.connect(visibilidade)
    servidor.newConnection.connect(lambda: (servidor.nextPendingConnection().deleteLater(), mostrar()))

    if "--tray" not in argumentos or not tem_tabuleiro:
        mostrar()
    visibilidade() if janela.isVisible() else None
    codigo = app.exec()
    # O motor tem de morrer antes da ponte, senão o QML lê propriedades de nada
    del motor
    return codigo
