# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 Piizz
"""Tudo o que o Trailbrake sabe fazer sem janela: volante, perfis e jogos."""
import fcntl
import glob
import json
import os
import re
import struct
import time
from pathlib import Path

VERSAO = "1.5.2"

PEDAIS = ("embraiagem", "travao", "acelerador")


# ------------------------------------------------------------------- tradução
# O código tem os textos em inglês, que é a língua de origem. Cada
# idiomas/<língua>.json traz outra, que se escolhe na página System.

IDIOMAS = Path(__file__).parent / "idiomas"
LINGUA, TRADUCAO = "en", {}


def linguas():
    """[(código, nome)], inglês primeiro."""
    lista = [("en", "English")]
    for f in sorted(IDIOMAS.glob("*.json")):
        try:
            lista.append((f.stem, json.loads(f.read_text("utf-8")).get("_language", f.stem)))
        except (OSError, ValueError):
            pass
    return lista


def usar_lingua(codigo):
    global LINGUA, TRADUCAO
    LINGUA, TRADUCAO = "en", {}
    if codigo in (c for c, _nome in linguas()[1:]):
        LINGUA, TRADUCAO = codigo, json.loads((IDIOMAS / f"{codigo}.json").read_text("utf-8"))


def _(texto):
    return TRADUCAO.get(texto) or texto

# Eixos do kernel (evdev)
ABS_X, ABS_Y, ABS_Z, ABS_RX, ABS_RY, ABS_RZ, ABS_THROTTLE = range(7)
ABS_HAT0X, ABS_HAT3Y = 0x10, 0x17
EV_FF, FF_GAIN, FF_AUTOCENTER = 0x15, 0x60, 0x61

# Que eixo é cada pedal, por omissão. Nos volantes de que não há certeza, o
# utilizador identifica-os na página Pedais.
EIXOS_TMX = {"acelerador": ABS_RZ, "travao": ABS_Y, "embraiagem": ABS_THROTTLE}
EIXOS_LG = {"acelerador": ABS_Y, "travao": ABS_Z, "embraiagem": ABS_RZ}
EIXOS_GPRO = {"acelerador": ABS_RX, "travao": ABS_RY, "embraiagem": ABS_RZ}
EIXOS_GERAL = {"acelerador": ABS_Z, "travao": ABS_RZ, "embraiagem": ABS_Y}

# Drivers que vêm em /usr/share/trailbrake/drivers. O "modulo" é o ficheiro que fica
# instalado; "melhora" quer dizer que o kernel já serve e este é opcional.
DRIVERS = {
    "hid-tmff2": {"modulo": "hid-tmff-new", "volantes": "Thrustmaster T300, T248, T128, T598, TX, TS-XW, TS-PC"},
    "hid-fanatecff": {"modulo": "hid-fanatec", "volantes": "Fanatec CSL, ClubSport, DD, Podium"},
    "new-lg4ff": {"modulo": "hid-logitech", "melhora": True,
                  "volantes": "Logitech G25, G27, G29, G923 PS and older"},
    "logitech-trueforce": {"modulo": "hid-logitech-dd", "volantes": "Logitech G PRO, RS50"},
    "simagic-ff": {"modulo": "hid-simagic-ff", "volantes": "Simagic Alpha, EVO"},
    "universal-pidff": {"modulo": "hid_universal_pidff",
                        "volantes": "Moza, Cammus, Asetek, PXN, VRS on kernels before 6.15"},
}


def _v(nome, maximo=None, eixos=EIXOS_GERAL, driver=None, solto_em_cima=False, **mais):
    return {"nome": nome, "max": maximo, "eixos": eixos, "driver": driver,
            "cima": solto_em_cima, **mais}


def _tm(nome, maximo, eixos=EIXOS_GERAL, driver="hid-tmff2"):
    return _v("Thrustmaster " + nome, maximo, eixos, driver, True)


def _lg(nome, maximo, eixos=EIXOS_LG, driver="new-lg4ff"):
    return _v("Logitech " + nome, maximo, eixos, driver, True)


VOLANTES = {
    "044f:b67f": _tm("TMX", 900, EIXOS_TMX, "trailbrake"),
    "044f:b677": _tm("T150", 1080, EIXOS_TMX, "trailbrake"),
    "044f:b696": _tm("T248", 900, EIXOS_TMX),
    "044f:b66d": _tm("T300RS", 1080), "044f:b66e": _tm("T300RS", 1080),
    "044f:b66f": _tm("T300RS", 1080), "044f:b669": _tm("TX", 900),
    "044f:b692": _tm("TS-XW", 1080), "044f:b689": _tm("TS-PC", 1080),
    "046d:c295": _lg("MOMO Force", 270), "046d:ca03": _lg("MOMO Racing", 270),
    "046d:c294": _lg("Driving Force", 270), "046d:c298": _lg("Driving Force Pro", 900),
    "046d:c29a": _lg("Driving Force GT", 900),
    "046d:c299": _lg("G25", 900, EIXOS_GERAL), "046d:c29b": _lg("G27", 900, EIXOS_GERAL),
    "046d:c24f": _lg("G29", 900, EIXOS_GERAL),
    "046d:c266": _lg("G923", 900, EIXOS_GERAL), "046d:c267": _lg("G923", 900, EIXOS_GERAL),
    "046d:c262": _lg("G920", 900, driver=None),
    "046d:c26e": _lg("G923 Xbox", 900, driver=None),
    "046d:c268": _lg("G PRO", 1080, EIXOS_GPRO, "logitech-trueforce"),
    "046d:c272": _lg("G PRO", 1080, EIXOS_GPRO, "logitech-trueforce"),
    "046d:c276": _lg("RS50", 1080, EIXOS_GPRO, "logitech-trueforce"),
    **{f"0eb7:{pid}": _v("Fanatec " + nome, maximo, driver="hid-fanatecff") for pid, nome, maximo in (
        ("0020", "CSL DD / DD Pro / ClubSport DD", 1080), ("0e03", "CSL Elite", 1080),
        ("0005", "CSL Elite PS4", 1080), ("0001", "ClubSport V2", 900), ("0004", "ClubSport V2.5", 900),
        ("0006", "Podium DD1", 1080), ("0007", "Podium DD2", 1080), ("0011", "CSR Elite", 900))},
    **{i: _v("Simagic " + nome, 1080, driver="simagic-ff") for i, nome in (
        ("0483:0522", "Alpha / M10"), ("3670:0500", "EVO Sport"), ("3670:0501", "EVO"),
        ("3670:0502", "EVO Pro"))},
    # Protocolo aberto (PID): o kernel trata deles desde o 6.15
    **{i: _v(nome, driver="universal-pidff") for i, nome in (
        ("346e:0005", "Moza R3"), ("346e:0004", "Moza R5"), ("346e:0002", "Moza R9"),
        ("346e:0006", "Moza R12"), ("346e:0000", "Moza R16 / R21"), ("3416:0301", "Cammus C5"),
        ("3416:0302", "Cammus C12"), ("2433:f300", "Asetek Invicta"), ("2433:f301", "Asetek Forte"),
        ("2433:f303", "Asetek La Prima"), ("2433:f306", "Asetek Tony Kanaan"),
        ("11ff:3245", "PXN V10"), ("11ff:1212", "PXN V12"), ("11ff:1112", "PXN V12 Lite"),
        ("11ff:1211", "PXN V12 Lite"), ("36e6:400f", "PXN VD6"), ("11ff:2141", "Lite Star GT987"),
        ("0483:a355", "VRS DirectForce Pro"), ("045b:59d7", "FFBeast"),
        ("10f5:7077", "Turtle Beach VelocityOne Race"))},
    **{i: _v(nome) for i, nome in (
        ("1209:ffb0", "OpenFFBoard"), ("16d0:0d5a", "Simucube 1"), ("16d0:0d61", "Simucube 2 Sport"),
        ("16d0:0d60", "Simucube 2 Pro"), ("16d0:0d5f", "Simucube 2 Ultimate"),
        ("1fc9:804c", "AccuForce Pro"))},
}

# Pedais com USB próprio. Serve para lhes dar nome e para os oferecer logo; os que
# aqui não estejam também funcionam, depois de identificados na página Pedais.
PEDALEIRAS = {
    "044f:b371": "Thrustmaster T-LCM", "046d:c277": "Logitech RS Pedals",
    "0eb7:6204": "Fanatec CSL Elite", "0eb7:6205": "Fanatec CSL LC",
    "0eb7:6206": "Fanatec CSL Elite V2", "0eb7:183b": "Fanatec ClubSport V3",
    "30b7:1001": "Heusinkveld Sprint", "30b7:1003": "Heusinkveld Ultimate",
    "2433:f100": "Asetek Invicta", "2433:f101": "Asetek Forte",
    "3416:1018": "Cammus CP5", "3416:1019": "Cammus LC100",
    "0483:a3be": "VRS DirectForce Pro", "2497:5757": "SIMJACK PRO",
    "ddfd:5008": "Simsonn", "ddfd:6011": "Simsonn Plus X", "5487:5401": "SimRuito",
    "cafe:a301": "Simnet SP", "1209:3115": "Simgrade VX-Pro", "03eb:2406": "SIMTRECS ProPedal GT",
    "11ff:a301": "PXN A30", "1dd2:100c": "Leo Bodnar", "1dd2:22d0": "Leo Bodnar Load Cell",
}

# Volante ligado, mas ainda (ou preso) num dos modos de arranque
MODOS_ARRANQUE = {"044f:b67e", "044f:b65d", "044f:b664", "044f:b691", "044f:b69c", "044f:b6a5",
                  "046d:c261", "046d:c26d", "046d:c275"}

# Cada ajuste do perfil: ficheiros que o podem receber e o valor que é 100%
FICHEIROS = {
    "forca": (("gain", 65535), ("ff_strength", 100)),
    "centragem": (("autocenter", 65535),),
    "constante": (("constant_level", 100),),
    "vibracao": (("periodic_level", 100),),
    "mola": (("spring_level", 100),),
    "amortecedor": (("damper_level", 100), ("game_damper", 100)),
    "atrito": (("friction_level", 100), ("game_friction", 100)),
}
EFEITOS = ("constante", "vibracao", "mola", "amortecedor", "atrito")

# Pedal que divide o eixo com o acelerador, conforme "combinar"
COMBINADO = {1: "travao", 2: "embraiagem"}

# Jogos de condução na Steam. Serve só para os mostrar primeiro; qualquer outro
# jogo instalado também pode ter perfil.
JOGOS_CORRIDAS = {
    "244210", "805550", "3058630", "266410", "365960", "1066890", "431600",
    "211500", "310560", "690790", "421020", "1038250", "1849250", "1462810",
    "1080110", "1134570", "1692250", "2108330", "2488620", "3059520",
    "1293830", "1551360", "2440510", "284160", "227300", "270880", "378860",
    "2399420", "228380", "703860", "1307710", "635260",
}

GERAL = "geral"
# Os efeitos só entram no perfil quando o utilizador lhes mexe: até lá vale o
# que cada driver usa de origem.
PADRAO = {"angulo": 900, "forca": 75, "centragem": 0, "combinar": 0}
ANGULO_MIN, ANGULO_MAX = 40, 2520
FOLGA_MAX = 30


def limitar(valor, minimo, maximo):
    return max(minimo, min(maximo, valor))


# ---------------------------------------------------------------- configuração

class Config:
    """Perfis e calibração, num JSON em ~/.config/trailbrake."""

    def __init__(self, pasta=None):
        base = os.environ.get("XDG_CONFIG_HOME") or os.path.expanduser("~/.config")
        self.ficheiro = Path(pasta or Path(base) / "trailbrake") / "config.json"
        self.dados = {"ativo": GERAL, "perfis": {GERAL: dict(PADRAO)}, "pedais": {},
                      "eixos": {}, "auto": True, "tabuleiro": True, "lingua": "en"}
        self.ler()
        usar_lingua(self.dados["lingua"])

    def ler(self):
        try:
            lido = json.loads(self.ficheiro.read_text("utf-8"))
        except FileNotFoundError:
            return
        except (OSError, ValueError):
            # Ficheiro estragado: guarda-se ao lado em vez de o apagar
            try:
                os.replace(self.ficheiro, self.ficheiro.with_suffix(".estragado.json"))
            except OSError:
                pass
            return
        if not isinstance(lido, dict):
            return
        for chave, omissao in self.dados.items():
            if isinstance(lido.get(chave), type(omissao)):
                self.dados[chave] = lido[chave]
        perfis = {}
        for ident, p in self.dados["perfis"].items():
            if isinstance(p, dict):
                perfis[ident] = self.validar(p)
        perfis.setdefault(GERAL, dict(PADRAO))
        self.dados["perfis"] = perfis
        if self.dados["ativo"] not in perfis:
            self.dados["ativo"] = GERAL

    @staticmethod
    def validar(p):
        def numero(chave, minimo, maximo):
            v = p.get(chave)
            if isinstance(v, bool) or not isinstance(v, (int, float)):
                return PADRAO[chave]
            return int(limitar(v, minimo, maximo))
        bom = {"angulo": numero("angulo", ANGULO_MIN, ANGULO_MAX),
               "forca": numero("forca", 0, 100),
               "centragem": numero("centragem", 0, 100),
               "combinar": numero("combinar", 0, 2)}
        for efeito in EFEITOS:
            v = p.get(efeito)
            if isinstance(v, (int, float)) and not isinstance(v, bool):
                bom[efeito] = int(limitar(v, 0, 100))
        if isinstance(p.get("nome"), str):
            bom["nome"] = p["nome"]
        return bom

    def gravar(self):
        self.ficheiro.parent.mkdir(parents=True, exist_ok=True)
        novo = self.ficheiro.with_suffix(".novo")
        novo.write_text(json.dumps(self.dados, indent=1, ensure_ascii=False), "utf-8")
        os.replace(novo, self.ficheiro)

    @property
    def ativo(self):
        return self.dados["ativo"]

    def perfil(self, ident=None):
        return self.dados["perfis"][ident or self.ativo]

    def limites_pedal(self, usb_id, pedal):
        """(solto, a_fundo) em valores do eixo, ou None sem calibração."""
        v = self.dados["pedais"].get(usb_id)
        v = v.get(pedal) if isinstance(v, dict) else None
        if (isinstance(v, list) and len(v) == 2 and
                all(isinstance(n, int) and not isinstance(n, bool) for n in v) and v[0] != v[1]):
            return tuple(v)
        return None

    def folga(self, usb_id, pedal):
        """Percentagem do início do curso que não conta (pé pousado)."""
        v = self.dados["pedais"].get(usb_id)
        v = v.get("folga") if isinstance(v, dict) else None
        v = v.get(pedal) if isinstance(v, dict) else None
        return int(limitar(v, 0, FOLGA_MAX)) if isinstance(v, (int, float)) else 0

    def curso(self, usb_id, pedal, origem):
        """(solto, a_fundo) que valem de facto, com calibração e folga."""
        solto, fundo = self.limites_pedal(usb_id, pedal) or origem
        return round(solto + (fundo - solto) * self.folga(usb_id, pedal) / 100), fundo

    def eixo_pedal(self, usb_id, pedal):
        """(código, solto_em_cima) identificado pelo utilizador, ou None."""
        v = self.dados["eixos"].get(usb_id)
        v = v.get(pedal) if isinstance(v, dict) else None
        if isinstance(v, list) and len(v) == 2 and isinstance(v[0], int) and 0 <= v[0] < 64:
            return v[0], bool(v[1])
        return None


# --------------------------------------------------------------------- volante

def _ler(caminho):
    try:
        with open(caminho) as f:
            return f.read().strip()
    except OSError:
        return None


def _ioc(direcao, numero, tamanho):
    return direcao << 30 | tamanho << 16 | ord("E") << 8 | numero


class Eixos:
    """Um dispositivo com pedais: o volante ou uma pedaleira USB."""

    info = {"eixos": {}, "cima": False}
    nosso = False
    combinavel = False

    def __init__(self, evento, usb_id, sysfs):
        self.evento = evento            # /dev/input/eventN
        self.usb_id = usb_id
        self.sysfs = sysfs
        self.fabrica = {}               # limites dos eixos antes de calibrar

    # O kernel guarda os limites de cada eixo, e é por eles que os jogos se
    # guiam. Estreitá-los é a calibração.
    def ler_eixo(self, fd, codigo):
        b = bytearray(24)
        fcntl.ioctl(fd, _ioc(2, 0x40 + codigo, 24), b)
        return list(struct.unpack("6i", b))     # valor, min, max, fuzz, flat, res

    def limites_eixo(self, fd, codigo, minimo, maximo):
        a = self.ler_eixo(fd, codigo)
        # fuzz e flat são a zona morta que o kernel inventa para joysticks gastos.
        # Num pedal fica a meio do curso, e num load cell sente-se a travar.
        novo = [a[0], minimo, maximo, 0, 0, a[5]]
        if novo != a:
            fcntl.ioctl(fd, _ioc(1, 0xc0 + codigo, 24), struct.pack("6i", *novo))

    def eixos_presentes(self, fd):
        b = bytearray(8)
        fcntl.ioctl(fd, _ioc(2, 0x20 + 0x03, 8), b)
        bits = int.from_bytes(b, "little")
        return [c for c in range(64) if bits >> c & 1]

    def ler_fabrica(self, fd, config):
        """Guarda os limites originais. Um eixo já calibrado por nós não serve:
        para esse, vale o que ficou escrito quando foi calibrado."""
        guardados = config.dados["pedais"].get(self.usb_id, {}).get("fabrica", {})
        for c in self.eixos_presentes(fd):
            g = guardados.get(str(c))
            if isinstance(g, list) and len(g) == 2:
                self.fabrica[c] = tuple(g)
            elif self.nosso and c in self.info["eixos"].values():
                self.fabrica[c] = (0, 1023)
            else:
                self.fabrica.setdefault(c, tuple(self.ler_eixo(fd, c)[1:3]))

    def eixos_de_pedal(self):
        """Os eixos que podem ser um pedal."""
        return [c for c, (minimo, maximo) in self.fabrica.items()
                if not ABS_HAT0X <= c <= ABS_HAT3Y and maximo - minimo >= 100]

    def pedal(self, config, pedal):
        """(código, solto, a fundo) de origem, ou None se não o tem."""
        eixo = config.eixo_pedal(self.usb_id, pedal)
        if not eixo and pedal in self.info["eixos"]:
            eixo = self.info["eixos"][pedal], self.info["cima"]
        if not eixo or eixo[0] not in self.fabrica:
            return None
        codigo, cima = eixo
        minimo, maximo = self.fabrica[codigo]
        return (codigo, maximo, minimo) if cima else (codigo, minimo, maximo)

    def calibrar(self, fd, config):
        self.ler_fabrica(fd, config)
        limites = {c: self.fabrica[c] for c in self.fabrica if not ABS_HAT0X <= c <= ABS_HAT3Y}
        combinar = config.perfil()["combinar"] if self.combinavel else 0
        for pedal in PEDAIS:
            p = self.pedal(config, pedal)
            # Combinados, o acelerador e o outro pedal já não têm o curso de um só
            if p and not (combinar and pedal in ("acelerador", COMBINADO[combinar])):
                limites[p[0]] = config.curso(self.usb_id, pedal, p[1:])
        for c, lim in limites.items():
            self.limites_eixo(fd, c, min(lim), max(lim))


class Pedaleira(Eixos):
    """Pedais ligados ao computador por USB próprio."""

    def __init__(self, evento, usb_id, sysfs, nome):
        super().__init__(evento, usb_id, sysfs)
        self.nome = PEDALEIRAS.get(usb_id) or nome or _("USB pedals")

    def interessa(self, config):
        """Conhecida, ou já identificada pelo utilizador."""
        return self.usb_id in PEDALEIRAS or bool(config.dados["eixos"].get(self.usb_id))


class Volante(Eixos):
    """Um volante pronto: ajustes no sysfs e eixos no evdev."""

    def __init__(self, evento, usb_id, sysfs):
        super().__init__(evento, usb_id, sysfs)
        self.info = VOLANTES[usb_id]
        self.nome = self.info["nome"]
        self.nosso = self.info["driver"] == "trailbrake"
        self.max = self.info["max"] or 900
        self.min = 270 if self.nosso else 90 if usb_id.startswith("0eb7") else ANGULO_MIN

    @property
    def firmware(self):
        return _ler(f"{self.sysfs}/firmware_version") or _ler(f"{self.sysfs}/fw_version") or ""

    @property
    def driver(self):
        return os.path.basename(os.path.realpath(f"{self.sysfs}/driver"))

    def tem(self, atributo):
        return os.path.exists(f"{self.sysfs}/{atributo}")

    def _ficheiro(self, ajuste):
        for nome, cem in FICHEIROS[ajuste]:
            if self.tem(nome):
                return nome, cem
        return None

    def _f_angulo(self):
        return next((f for f in ("range", "max_angle") if self.tem(f)), None)

    def tem_angulo(self):
        return self._f_angulo() is not None

    def tem_efeito(self, efeito):
        return self._ficheiro(efeito) is not None

    def tem_combinar(self):
        return self.tem("combine_pedals")

    combinavel = property(tem_combinar)

    def padrao_efeito(self):
        # Os outros drivers seguem o Oversteer, que começa em 30
        return 100 if self.nosso or self.tem("game_damper") else 30

    def efeito(self, perfil, nome):
        return perfil.get(nome, self.padrao_efeito())

    def pode_escrever(self):
        nomes = [f for f in ("range", "max_angle", "gain") if self.tem(f)]
        return all(os.access(f"{self.sysfs}/{f}", os.W_OK) for f in nomes) and \
            os.access(self.evento, os.W_OK)

    def _escrever(self, atributo, valor):
        # Só o que mudou: repetir o ângulo a meio de uma curva podia sentir-se
        if _ler(f"{self.sysfs}/{atributo}") == str(valor):
            return
        with open(f"{self.sysfs}/{atributo}", "w") as f:
            f.write(str(valor))

    def _evento_ff(self, pares):
        """Força e centragem pela via comum do Linux, sem ficheiro no driver."""
        with open(f"{self.evento}", "wb", buffering=0) as f:
            for codigo, valor in pares:
                f.write(struct.pack("llHHi", 0, 0, EV_FF, codigo, valor))

    def angulo(self):
        f = self._f_angulo()
        v = _ler(f"{self.sysfs}/{f}") if f else None
        return int(v) if v and v.isdigit() else None

    def aplicar(self, perfil):
        f = self._f_angulo()
        if f:
            self._escrever(f, limitar(perfil["angulo"], self.min, self.max))
        comuns = []
        for ajuste, codigo in (("forca", FF_GAIN), ("centragem", FF_AUTOCENTER)):
            alvo = self._ficheiro(ajuste)
            if alvo:
                self._escrever(alvo[0], round(perfil[ajuste] * alvo[1] / 100))
            else:
                comuns.append((codigo, round(perfil[ajuste] * 65535 / 100)))
        if comuns:
            self._evento_ff(comuns)
        for nome in EFEITOS:
            alvo = self._ficheiro(nome)
            if alvo:
                self._escrever(alvo[0], round(self.efeito(perfil, nome) * alvo[1] / 100))
        if self.tem_combinar():
            self._escrever("combine_pedals", perfil["combinar"])

    def centrar(self):
        if self.tem("autocenter"):
            self._escrever("autocenter", 65535)
        else:
            self._evento_ff([(FF_AUTOCENTER, 65535)])


def _eventos(raiz):
    """(evento, usb_id, sysfs, tem_ff) dos volantes conhecidos."""
    caminhos = glob.glob(f"{raiz}/class/input/event*")
    for ev in sorted(caminhos, key=lambda c: int(c.rsplit("event", 1)[1])):
        usb = f"{_ler(f'{ev}/device/id/vendor')}:{_ler(f'{ev}/device/id/product')}"
        if usb not in VOLANTES:
            continue
        ff = (_ler(f"{ev}/device/capabilities/ff") or "0").replace(" ", "").strip("0")
        eixos = int((_ler(f"{ev}/device/capabilities/abs") or "0").split()[-1], 16)
        if eixos & 1:
            yield "/dev/input/" + os.path.basename(ev), usb, \
                os.path.realpath(f"{ev}/device/device"), bool(ff)


def procurar_volante(raiz="/sys"):
    """O primeiro volante pronto a usar, ou None."""
    for evento, usb, sysfs, tem_ff in _eventos(raiz):
        if tem_ff:
            return Volante(evento, usb, sysfs)
    return None


def procurar_pedaleiras(raiz="/sys"):
    """Tudo o que pode ser uma pedaleira: joysticks que não são volantes."""
    lista = []
    for ev in glob.glob(f"{raiz}/class/input/event*"):
        usb = f"{_ler(f'{ev}/device/id/vendor')}:{_ler(f'{ev}/device/id/product')}"
        if usb in VOLANTES or usb in MODOS_ARRANQUE or _ler(f"{ev}/device/id/bustype") not in ("0003", "0005"):
            continue
        def bits(nome, onde="capabilities/"):
            partes = (_ler(f"{ev}/device/{onde}{nome}") or "0").split()
            return sum(int(p, 16) << 64 * i for i, p in enumerate(reversed(partes)))
        eixos = bits("abs")
        # Fora: ratos (EV_REL), ecrãs e painéis táteis (ABS_MT, BTN_TOUCH) e
        # sensores de movimento dos comandos (INPUT_PROP_ACCELEROMETER)
        if not eixos & 0xffff or eixos >> 0x2f or bits("rel") or bits("key") >> 0x14a & 1 or \
                bits("properties", "") >> 6 & 1:
            continue
        lista.append(Pedaleira("/dev/input/" + os.path.basename(ev), usb,
                               os.path.realpath(f"{ev}/device/device"), _ler(f"{ev}/device/name")))
    return sorted(lista, key=lambda p: (p.usb_id not in PEDALEIRAS, p.evento))


def estado_usb(raiz="/sys"):
    """Porque é que não há volante: ('nada' | 'arranque' | 'sem_driver', usb_id)."""
    visto = ("nada", "")
    for d in glob.glob(f"{raiz}/bus/usb/devices/*"):
        usb = f"{_ler(f'{d}/idVendor')}:{_ler(f'{d}/idProduct')}"
        if usb in VOLANTES:
            return "sem_driver", usb
        if usb in MODOS_ARRANQUE:
            visto = ("arranque", usb)
    return visto


def driver_instalado(chave):
    if os.path.exists(f"/var/lib/trailbrake/{chave}"):
        return True
    if DRIVERS[chave].get("melhora"):
        return False        # tem o nome de um módulo do kernel, não dá para distinguir
    base = f"/lib/modules/{os.uname().release}"
    nome = re.sub("[-_]", "[-_]", DRIVERS[chave]["modulo"])
    return any(glob.glob(f"{base}/{p}/**/{nome}.ko*", recursive=True) or
               glob.glob(f"{base}/{p}/{nome}.ko*") for p in ("updates", "extra", "kernel/drivers/hid"))


def modulos_carregados():
    try:
        with open("/proc/modules") as f:
            nomes = {linha.split()[0] for linha in f}
    except OSError:
        return False
    return {"trailbrake_init", "hid_trailbrake"} <= nomes


# ----------------------------------------------------------------------- Steam

def pastas_steam():
    for p in ("~/.local/share/Steam", "~/.steam/steam", "~/.steam/root",
              "~/.var/app/com.valvesoftware.Steam/.local/share/Steam"):
        p = os.path.realpath(os.path.expanduser(p))
        if os.path.isdir(f"{p}/steamapps"):
            return p
    return None


def _capa(steam, appid):
    base = f"{steam}/appcache/librarycache"
    # Primeiro as deitadas, que é a forma dos cartões
    for nome in (f"{base}/{appid}/header.jpg", f"{base}/{appid}/*/library_header.jpg",
                 f"{base}/{appid}/library_header.jpg", f"{base}/{appid}_header.jpg",
                 f"{base}/{appid}/library_600x900.jpg", f"{base}/{appid}/*/library_capsule.jpg",
                 f"{base}/{appid}_library_600x900.jpg"):
        achados = glob.glob(nome)
        if achados:
            return achados[0]
    return ""


def jogos_steam(steam=None):
    """Jogos instalados: [{id, nome, capa, corridas}], corridas primeiro."""
    steam = steam or pastas_steam()
    if not steam:
        return []
    pastas = {steam}
    texto = _ler(f"{steam}/steamapps/libraryfolders.vdf") or ""
    pastas.update(p.replace("\\\\", "\\") for p in re.findall(r'"path"\s+"([^"]+)"', texto))
    jogos = {}
    for pasta in pastas:
        for m in glob.glob(f"{glob.escape(pasta)}/steamapps/appmanifest_*.acf"):
            try:
                t = Path(m).read_text("utf-8", "replace")
            except OSError:
                continue
            ident = re.search(r'"appid"\s+"(\d+)"', t)
            nome = re.search(r'"name"\s+"([^"]+)"', t)
            if not ident or not nome:
                continue
            # Ferramentas que a Steam instala como se fossem jogos
            if re.match(r"(Proton|Steam Linux Runtime|Steamworks Common)", nome[1]):
                continue
            jogos[ident[1]] = {"id": ident[1], "nome": nome[1], "capa": _capa(steam, ident[1]),
                               "corridas": ident[1] in JOGOS_CORRIDAS}
    return sorted(jogos.values(), key=lambda j: (not j["corridas"], j["nome"].lower()))


def jogo_a_correr(proc="/proc"):
    """appid do jogo da Steam aberto, pelo ambiente dos processos do utilizador."""
    for p in glob.glob(f"{proc}/[0-9]*/environ"):
        try:
            with open(p, "rb") as f:
                ambiente = f.read()
        except OSError:
            continue
        m = re.search(rb"(?:^|\0)SteamAppId=(\d+)", ambiente)
        if m and m[1] not in (b"0", b"769"):
            return m[1].decode()
    return None


# ------------------------------------------------------------ sem janela (udev)

def aplicar_sem_janela(espera=4.0):
    """Chamado quando se liga um volante ou uma pedaleira: repõe o perfil e a
    calibração. Espera um pouco, porque costumam aparecer uns atrás dos outros
    e o udev ainda lhes está a dar permissões."""
    config, feitos = Config(), set()
    fim = time.monotonic() + espera
    while time.monotonic() < fim:
        v = procurar_volante()
        for d in ([v] if v else []) + [p for p in procurar_pedaleiras() if p.interessa(config)]:
            if d.evento in feitos or not os.access(d.evento, os.R_OK | os.W_OK) or \
                    (d is v and not v.pode_escrever()):
                continue
            try:
                if d is v:
                    v.aplicar(config.perfil())
                fd = os.open(d.evento, os.O_RDWR | os.O_CLOEXEC)
            except OSError:
                continue
            try:
                d.calibrar(fd, config)
                feitos.add(d.evento)
                fim = time.monotonic() + espera
            except OSError:
                pass
            finally:
                os.close(fd)
        time.sleep(0.2)
    return 0
