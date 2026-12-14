/* Ritmotron by DarthPoti - panel acoplable y ventana del resumen (Qt)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Estilo comun de la gama Tron (el mismo que TotalChatron y Privatron). El
 * panel (Paneles › Ritmotron) es lo que miras durante el directo: semaforo
 * con el tiempo que llevas callado, nivel del micro, el ultimo aviso (que
 * parpadea al llegar), los mensajes sin atender con su boton «Atendido» y
 * el proximo recordatorio. La ventana del resumen enseña la grafica minuto
 * a minuto del directo. Solo habla con el plugin por struct rt_core_api
 * (ui-api.h): en Windows esto va en ritmotron-ui.dll (MSVC). */
#include "ui-api.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDesktopServices>
#include <QDockWidget>
#include <QFontDatabase>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QRect>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QTimer>
#include <QToolTip>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <vector>

namespace {

const rt_core_api *A = nullptr;

QString u8(const char *s)
{
	return QString::fromUtf8(s ? s : "");
}

QString T(const char *key)
{
	return u8(A->text(key));
}

QString esc(const QString &s)
{
	return s.toHtmlEscaped();
}

/* ------------------------------------------------------------ estilo comun */

const char *kVerde = "#53b25d";
const char *kAmbar = "#e9b949";
const char *kRojo = "#cf4655";
const char *kAzul = "#3e8fd6";
const char *kGris = "#7d8896";

const char *kSheet =
	"QWidget{background:#11161d;color:#e6ebf0;font-size:13px;}"
	"QLabel{background:transparent;}"
	"QLabel#hint{color:#7d8896;}"
	"QLabel#section{color:#3e8fd6;font-weight:bold;letter-spacing:1px;}"
	"QFrame#card{background:#1a212b;border:1px solid #263041;border-radius:8px;}"
	"QComboBox,QPlainTextEdit{background:#1a212b;color:#e6ebf0;border:1px solid #263041;"
	"border-radius:6px;padding:5px 8px;}"
	"QComboBox QAbstractItemView{background:#1a212b;color:#e6ebf0;selection-background-color:#1f3a66;}"
	"QPushButton{background:#1a212b;color:#e6ebf0;border:1px solid #33435a;border-radius:6px;padding:6px 12px;"
	"font-weight:600;}"
	"QPushButton:hover{border-color:#3e8fd6;}"
	"QPushButton:checked{background:#1f3a66;border-color:#3e8fd6;}"
	"QPushButton#primary{background:#3e8fd6;border-color:#3e8fd6;color:#ffffff;}"
	"QPushButton#ok{color:#53b25d;border-color:#2f5a35;padding:2px 8px;}"
	"QPushButton#ok:hover{border-color:#53b25d;}"
	"QPushButton#link{background:transparent;border:none;color:#b6c2cf;font-weight:normal;padding:2px 6px;}"
	"QPushButton#link:hover{color:#ffffff;}"
	"QCheckBox{background:transparent;}"
	"QScrollArea{border:none;}"
	"QScrollBar:vertical{background:#11161d;width:10px;}"
	"QScrollBar::handle:vertical{background:#263041;border-radius:5px;min-height:30px;}";

QString logo_html(int px)
{
	return QString("<span style=\"color:#e6ebf0;font-weight:800;font-size:%1px;letter-spacing:1px;\">RITMO</span>"
		       "<span style=\"color:#3e8fd6;font-weight:800;font-size:%1px;letter-spacing:1px;\">TRON</span>")
		.arg(px);
}

QString mmss(int s)
{
	if (s < 0)
		s = 0;
	if (s >= 3600)
		return QString("%1:%2:%3").arg(s / 3600).arg(s / 60 % 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0'));
	return QString("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QChar('0'));
}

QString duracion(int s)
{
	if (s >= 3600)
		return QString("%1 h %2 min").arg(s / 3600).arg(s / 60 % 60);
	if (s >= 60)
		return QString("%1 min").arg(s / 60);
	return QString("%1 s").arg(s);
}

struct Red {
	const char *id, *chip, *color;
};
const Red kRedes[] = {{"twitch", "TW", "#8b6fd6"}, {"kick", "KK", "#53b25d"}, {"youtube", "YT", "#d65252"}};

QString chip_html(const char *plat)
{
	for (const Red &r : kRedes)
		if (!std::strcmp(plat, r.id))
			return QString("<span style=\"background:%1;color:#ffffff;font-weight:700;font-size:10px;\">&nbsp;%2&nbsp;</span>")
				.arg(r.color, r.chip);
	return QString("<span style=\"color:#7d8896;\">%1</span>").arg(esc(u8(plat)));
}

QLabel *section(const QString &t)
{
	auto *l = new QLabel(t.toUpper());
	l->setObjectName("section");
	return l;
}

QFrame *card()
{
	auto *f = new QFrame();
	f->setObjectName("card");
	return f;
}

/* ------------------------------------------------------------ almacen */

/* Avisos del almacen atados a su widget: se olvidan solos cuando el widget
 * desaparece (al cerrar OBS el panel se destruye antes que el almacen). */
class Listeners {
	std::vector<std::pair<QPointer<QObject>, std::function<void()>>> v;

public:
	void add(QObject *owner, std::function<void()> f) { v.emplace_back(owner, std::move(f)); }
	void operator()()
	{
		auto copy = v;
		for (auto &p : copy)
			if (p.first)
				p.second();
		v.erase(std::remove_if(v.begin(), v.end(), [](auto &p) { return p.first.isNull(); }), v.end());
	}
};

void open_resumen(int i);

class Store : public QObject {
public:
	static Store *get()
	{
		static Store *s = new Store();
		return s;
	}
	static bool stopped;
	void stop()
	{
		stopped = true;
		timer.stop();
	}
	rt_ui_estado e{};
	Listeners on_change;

private:
	QTimer timer;
	uint32_t resumen_seq = 0;
	bool first = true;
	Store()
	{
		connect(&timer, &QTimer::timeout, this, [this]() { poll(); });
		timer.start(250);
		poll();
	}
	void poll()
	{
		if (stopped)
			return;
		A->estado(&e);
		if (!first && e.resumen_seq != resumen_seq && e.resumen_auto)
			open_resumen(-1);
		resumen_seq = e.resumen_seq;
		first = false;
		on_change();
	}
};
bool Store::stopped = false;

/* ------------------------------------------------------------ semaforo */

/* Circulo con el tiempo que llevas callado; el anillo se llena hasta el aviso */
class Semaforo : public QWidget {
public:
	QColor color = QColor(kGris);
	double frac = 0;
	QString grande, peque;
	Semaforo()
	{
		setMinimumSize(140, 160);
		setStyleSheet("background:transparent;");
	}
	QSize sizeHint() const override { return QSize(170, 175); }

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing);
		int d = std::min(width(), height() - 24) - 8;
		QRectF r((width() - d) / 2.0, 2, d, d);
		QColor fondo = color;
		fondo.setAlpha(38);
		p.setPen(Qt::NoPen);
		p.setBrush(fondo);
		p.drawEllipse(r);
		p.setBrush(Qt::NoBrush);
		p.setPen(QPen(QColor("#263041"), 7));
		p.drawEllipse(r.adjusted(4, 4, -4, -4));
		if (frac > 0) {
			p.setPen(QPen(color, 7, Qt::SolidLine, Qt::RoundCap));
			int span = -(int)(std::min(1.0, frac) * 360 * 16);
			p.drawArc(r.adjusted(4, 4, -4, -4), 90 * 16, span);
		}
		QFont f = font();
		f.setBold(true);
		f.setPixelSize(std::max(18, d / 4));
		p.setFont(f);
		p.setPen(QColor("#e6ebf0"));
		p.drawText(r, Qt::AlignCenter, grande);
		f.setBold(false);
		f.setPixelSize(12);
		p.setFont(f);
		p.setPen(color.lighter(125));
		p.drawText(QRectF(0, r.bottom() + 3, width(), 18), Qt::AlignHCenter | Qt::AlignVCenter, peque);
	}
};

/* Nivel del micro con la marca del umbral de voz */
class Nivel : public QWidget {
public:
	float db = -90, umbral = -45;
	bool voz = false;
	Nivel()
	{
		setFixedHeight(12);
		setStyleSheet("background:transparent;");
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing);
		auto x = [this](float v) { return (std::min(0.f, std::max(-70.f, v)) + 70.f) / 70.f * (width() - 2) + 1; };
		QRectF r(0, 2, width(), height() - 4);
		p.setPen(Qt::NoPen);
		p.setBrush(QColor("#263041"));
		p.drawRoundedRect(r, 4, 4);
		p.setBrush(QColor(voz ? kVerde : "#4a5a70"));
		p.drawRoundedRect(QRectF(0, 2, x(db), height() - 4), 4, 4);
		p.setPen(QPen(QColor(kAmbar), 2));
		qreal ux = x(umbral);
		p.drawLine(QPointF(ux, 0), QPointF(ux, height()));
	}
};

/* ------------------------------------------------------------ panel acoplable */

class PendRow : public QWidget {
public:
	PendRow(const rt_ui_pend &m)
	{
		user = u8(m.user);
		auto *h = new QHBoxLayout(this);
		h->setContentsMargins(6, 4, 4, 4);
		h->setSpacing(6);
		static const char *kPrioKey[4] = {"Panel.Prio0", "Panel.Prio1", "Panel.Prio2", "Panel.Prio3"};
		static const char *kPrioColor[4] = {"#7d8896", "#e9b949", "#3e8fd6", "#d65bb5"};
		int pr = m.prio < 0 || m.prio > 3 ? 0 : m.prio;
		QString texto = u8(m.texto);
		QString corto = texto.length() > 90 ? texto.left(88) + "…" : texto;
		auto *l = new QLabel(QString("%1 <b>%2</b> <span style=\"color:%3;\">%4</span> "
					     "<span style=\"color:#7d8896;\">· %5</span><br>%6")
					     .arg(chip_html(m.plat), esc(user), kPrioColor[pr], T(kPrioKey[pr]),
						  mmss(m.espera_s), esc(corto)));
		l->setWordWrap(true);
		l->setToolTip(texto);
		h->addWidget(l, 1);
		auto *ok = new QPushButton("✓");
		ok->setObjectName("ok");
		ok->setToolTip(T("Panel.AtendidoUno"));
		ok->setFixedWidth(34);
		h->addWidget(ok, 0, Qt::AlignTop);
		connect(ok, &QPushButton::clicked, this, [this]() { A->atender(user.toUtf8().constData()); });
		setObjectName("pend");
		setStyleSheet(m.avisado ? "QWidget#pend{background:#1a212b;border-left:3px solid #cf4655;}"
					: "QWidget#pend{background:#1a212b;border-left:3px solid #263041;}");
		setAttribute(Qt::WA_StyledBackground, true);
	}

private:
	QString user;
};

/* ------------------------------------------------------------ ayuda: avisos solo en tus cascos */

class AyudaCascos : public QWidget {
public:
	AyudaCascos() : QWidget(nullptr, Qt::Window)
	{
		setWindowTitle(T("Cascos.Titulo"));
		setStyleSheet(kSheet);
		resize(560, 720);
		auto *v = new QVBoxLayout(this);
		v->setContentsMargins(16, 14, 16, 14);
		v->setSpacing(10);
		auto *head = new QHBoxLayout();
		head->addWidget(new QLabel(logo_html(18)));
		head->addWidget(new QLabel(QString("<span style=\"font-size:15px;font-weight:700;\">%1</span>")
						   .arg(esc(T("Cascos.Titulo")))));
		head->addStretch(1);
		v->addLayout(head);
		estado = new QLabel();
		estado->setWordWrap(true);
		v->addWidget(estado);
		/* beta 3: por que salida suenan los avisos */
		auto *sh = new QHBoxLayout();
		auto *sl = new QLabel(QString("<b>%1</b>").arg(esc(T("Salida"))));
		sh->addWidget(sl);
		salida = new QComboBox();
		salida->setToolTip(T("Salida.Ayuda"));
		salida->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
		salida->setMinimumContentsLength(18);
		sh->addWidget(salida, 1);
		auto *recarga = new QPushButton(QString::fromUtf8("\u21bb"));
		recarga->setToolTip(T("Salida.Recargar"));
		recarga->setFixedWidth(34);
		sh->addWidget(recarga);
		v->addLayout(sh);
		auto *sa = new QLabel(T("Salida.Ayuda"));
		sa->setWordWrap(true);
		sa->setObjectName("hint");
		v->addWidget(sa);
		llena_salidas();
		connect(salida, QOverload<int>::of(&QComboBox::activated), this, [this](int i) {
			QByteArray id = salida->itemData(i).toString().toUtf8();
			A->set_salida(id.constData());
			pinta();
		});
		connect(recarga, &QPushButton::clicked, this, [this]() { llena_salidas(); });
		auto *scroll = new QScrollArea();
		scroll->setWidgetResizable(true);
		scroll->setFrameShape(QFrame::NoFrame);
		auto *t = new QLabel(T("Cascos.Texto"));
		t->setWordWrap(true);
		t->setTextFormat(Qt::RichText);
		t->setAlignment(Qt::AlignTop | Qt::AlignLeft);
		t->setStyleSheet("QLabel{line-height:140%;padding:2px;}");
		scroll->setWidget(t);
		v->addWidget(scroll, 1);
		auto *bh = new QHBoxLayout();
		auto *pie = new QLabel(u8(A->footer()));
		pie->setObjectName("hint");
		bh->addWidget(pie);
		bh->addStretch(1);
		auto *probar = new QPushButton(T("Panel.ProbarPitido"));
		probar->setToolTip(T("Panel.ProbarPitidoAyuda"));
		auto *cerrar = new QPushButton(T("Resumen.Cerrar"));
		cerrar->setObjectName("primary");
		bh->addWidget(probar);
		bh->addWidget(cerrar);
		v->addLayout(bh);
		connect(probar, &QPushButton::clicked, this, []() { A->probar_pitido(); });
		connect(cerrar, &QPushButton::clicked, this, [this]() { close(); });
		connect(&reloj, &QTimer::timeout, this, [this]() { pinta(); });
		reloj.start(1000);
		pinta();
	}

private:
	QLabel *estado;
	QComboBox *salida;
	QTimer reloj;
	void llena_salidas()
	{
		rt_ui_salida l[48];
		int n = A->salidas(l, 48);
		QString elegida = u8(A->salida());
		QSignalBlocker bloquea(salida);
		salida->clear();
		int sel = -1;
		for (int i = 0; i < n; i++) {
			salida->addItem(u8(l[i].nombre), u8(l[i].id));
			if (u8(l[i].id) == elegida)
				sel = i;
		}
		if (sel < 0 && !elegida.isEmpty()) {
			/* la elegida no esta conectada ahora */
			salida->addItem(QString(T("Salida.NoEsta")).arg(elegida), elegida);
			sel = salida->count() - 1;
		}
		salida->setCurrentIndex(sel < 0 ? 0 : sel);
	}
	void pinta()
	{
		if (!isVisible() && estado->text().size())
			return;
		rt_ui_estado e{};
		A->estado(&e);
		const char *col = e.pitido_estado == 0 ? kVerde : e.pitido_estado == 1 ? kAmbar : kRojo;
		QString st = e.pitido_estado == 0 ? T("Cascos.EstadoOk")
			     : e.pitido_estado == 1 ? QString(T("Cascos.EstadoDuda")).arg(esc(u8(e.pitido_info)))
						    : QString(T("Cascos.EstadoFuga")).arg(esc(u8(e.pitido_info)));
		QString mon = e.pitido_monitor == 3   ? QString(T("Cascos.MonSalida")).arg(esc(u8(e.salida_nombre)))
			      : e.pitido_monitor == 1 ? T("Cascos.MonSolo")
			      : e.pitido_monitor == 2 ? T("Cascos.MonEmitir")
						      : T("Cascos.MonNo");
		QString err;
		if (e.pitido_monitor == 3 && e.salida_error[0])
			err = QString("<br><b style=\"color:%1;\">%2</b>")
				      .arg(kAmbar, esc(QString(T("Cascos.SalidaError")).arg(u8(e.salida_error))));
		estado->setText(QString("<div style=\"background:#1a212b;border:1px solid #263041;padding:8px;\">"
					"<b style=\"color:%1;\">● %2</b><br>%3%4</div>")
					.arg(col, st, QString(T("Cascos.Fuente")).arg(esc(u8(e.fuente_avisos)), mon), err));
	}
};

QPointer<AyudaCascos> g_cascos;

void open_cascos()
{
	if (!g_cascos)
		g_cascos = new AyudaCascos();
	g_cascos->show();
	g_cascos->raise();
	g_cascos->activateWindow();
}

class Dock : public QWidget {
public:
	Dock()
	{
		setObjectName("rtdock");
		setStyleSheet(kSheet);
		auto *v = new QVBoxLayout(this);
		v->setContentsMargins(8, 8, 8, 8);
		v->setSpacing(8);

		/* cabecera: logo, estado y pausa */
		auto *head = new QHBoxLayout();
		head->addWidget(new QLabel(logo_html(15)));
		estado = new QLabel();
		head->addWidget(estado);
		head->addStretch(1);
		pausa = new QPushButton("❚❚");
		pausa->setCheckable(true);
		pausa->setToolTip(T("Panel.PausaAyuda"));
		pausa->setFixedWidth(40);
		auto *ajustes = new QPushButton(T("Panel.AjustesCorto"));
		ajustes->setToolTip(T("Panel.Ajustes"));
		head->addWidget(pausa);
		head->addWidget(ajustes);
		v->addLayout(head);

		/* sin filtro: boton para ponerlo */
		falta = card();
		auto *fv = new QVBoxLayout(falta);
		auto *fl = new QLabel(T("Panel.SinFiltro"));
		fl->setWordWrap(true);
		fv->addWidget(fl);
		auto *anadir = new QPushButton(T("Panel.Anadir"));
		anadir->setObjectName("primary");
		fv->addWidget(anadir);
		v->addWidget(falta);

		/* semaforo y nivel */
		auto *sc = card();
		auto *sv = new QVBoxLayout(sc);
		sv->setContentsMargins(10, 8, 10, 10);
		sem = new Semaforo();
		sv->addWidget(sem, 1);
		nivel = new Nivel();
		nivel->setToolTip(T("Panel.NivelAyuda"));
		sv->addWidget(nivel);
		datos = new QLabel();
		datos->setObjectName("hint");
		datos->setStyleSheet("background:transparent;");
		datos->setAlignment(Qt::AlignCenter);
		sv->addWidget(datos);
		v->addWidget(sc, 1);

		/* aviso de pitido: donde suena y, si no puede sonar sin colarse, por que */
		pitido_card = new QFrame();
		auto *pc = new QHBoxLayout(pitido_card);
		pc->setContentsMargins(8, 4, 4, 4);
		pitido = new QLabel();
		pitido->setWordWrap(true);
		pc->addWidget(pitido, 1);
		auto *como = new QPushButton(T("Panel.CascosComo"));
		como->setObjectName("link");
		como->setToolTip(T("Cascos.Titulo"));
		pc->addWidget(como);
		v->addWidget(pitido_card);

		/* ultimo aviso */
		aviso = new QLabel();
		aviso->setWordWrap(true);
		aviso->setMinimumHeight(44);
		aviso->setTextFormat(Qt::RichText);
		v->addWidget(aviso);

		/* pendientes */
		auto *ph = new QHBoxLayout();
		pend_tit = section(T("Panel.Pendientes"));
		ph->addWidget(pend_tit);
		ph->addStretch(1);
		todo = new QPushButton(T("Panel.AtendidoTodo"));
		todo->setObjectName("ok");
		ph->addWidget(todo);
		v->addLayout(ph);
		auto *scroll = new QScrollArea();
		scroll->setWidgetResizable(true);
		scroll->setFrameShape(QFrame::NoFrame);
		auto *pw = new QWidget();
		plist = new QVBoxLayout(pw);
		plist->setContentsMargins(0, 0, 0, 0);
		plist->setSpacing(2);
		plist->addStretch(1);
		scroll->setWidget(pw);
		scroll->setMinimumHeight(70);
		v->addWidget(scroll, 1);
		vacio = new QLabel(T("Panel.SinPendientes"));
		vacio->setObjectName("hint");
		plist->insertWidget(0, vacio);

		/* proximo recordatorio y chat */
		rec = new QLabel();
		rec->setObjectName("hint");
		rec->setWordWrap(true);
		v->addWidget(rec);

		/* botones */
		auto *bh = new QHBoxLayout();
		prueba = new QPushButton(T("Panel.Prueba"));
		prueba->setCheckable(true);
		prueba->setToolTip(T("Panel.PruebaAyuda"));
		auto *probar = new QPushButton(T("Panel.ProbarPitido"));
		probar->setToolTip(T("Panel.ProbarPitidoAyuda"));
		auto *resumen = new QPushButton(T("Panel.Resumen"));
		bh->addWidget(prueba);
		bh->addWidget(probar);
		bh->addWidget(resumen);
		v->addLayout(bh);
		auto *foot = new QHBoxLayout();
		auto *pie = new QLabel(u8(A->footer()));
		pie->setObjectName("hint");
		foot->addWidget(pie);
		foot->addStretch(1);
		auto *guia = new QPushButton(T("Panel.Guia"));
		guia->setObjectName("link");
		foot->addWidget(guia);
		v->addLayout(foot);

		connect(pausa, &QPushButton::clicked, this, [](bool on) { A->set_pausa(on); });
		connect(ajustes, &QPushButton::clicked, this, []() { A->abrir_ajustes(); });
		connect(anadir, &QPushButton::clicked, this, []() {
			char n[128];
			if (A->anadir_al_micro(n, sizeof(n)))
				A->abrir_ajustes();
		});
		connect(todo, &QPushButton::clicked, this, []() { A->atender(nullptr); });
		connect(prueba, &QPushButton::clicked, this, [](bool on) { A->set_prueba(on); });
		connect(probar, &QPushButton::clicked, this, []() { A->probar_pitido(); });
		connect(como, &QPushButton::clicked, this, []() { open_cascos(); });
		connect(resumen, &QPushButton::clicked, this, []() { open_resumen(-1); });
		connect(guia, &QPushButton::clicked, this, []() { A->open_guide(); });
		connect(&parpadeo, &QTimer::timeout, this, [this]() {
			fase++;
			pinta_aviso();
		});
		Store::get()->on_change.add(this, [this]() { refresh(); });
		refresh();
	}

private:
	QLabel *estado, *datos, *pitido, *aviso, *pend_tit, *vacio, *rec;
	QPushButton *pausa, *todo, *prueba;
	QFrame *falta, *pitido_card;
	Semaforo *sem;
	Nivel *nivel;
	QVBoxLayout *plist;
	std::vector<QWidget *> filas;
	QString firma;
	uint32_t visto = 0;
	bool primero = true;
	QTimer parpadeo;
	int fase = 0;

	void pinta_aviso()
	{
		const rt_ui_estado &e = Store::get()->e;
		static const char *kTipoKey[3] = {"Panel.AvisoSilencio", "Panel.AvisoChat", "Panel.AvisoRecordatorio"};
		static const char *kTipoColor[3] = {"#cf4655", "#e9b949", "#3e8fd6"};
		int t = e.aviso_tipo < 0 || e.aviso_tipo > 2 ? 0 : e.aviso_tipo;
		if (e.aviso_seq == 0 || e.aviso_hace_s < 0) {
			aviso->setText(QString("<span style=\"color:#7d8896;\">%1</span>").arg(esc(T("Panel.SinAvisos"))));
			aviso->setStyleSheet("QLabel{background:#1a212b;border:1px solid #263041;border-radius:8px;padding:8px;}");
			return;
		}
		/* recien llegado: 12 s de parpadeo con el color del tipo */
		bool vivo = e.aviso_hace_s < 12;
		if (!vivo && parpadeo.isActive())
			parpadeo.stop();
		bool on = vivo && (fase % 2 == 0);
		QColor c(kTipoColor[t]);
		QString fondo = on ? c.darker(260).name() : "#1a212b";
		QString borde = vivo ? c.name() : "#263041";
		aviso->setStyleSheet(QString("QLabel{background:%1;border:2px solid %2;border-radius:8px;padding:8px;}")
					     .arg(fondo, borde));
		QString hace = vivo ? T("Panel.Ahora") : QString(T("Panel.Hace")).arg(duracion(e.aviso_hace_s));
		aviso->setText(QString("<span style=\"color:%1;font-weight:700;\">%2</span> "
				       "<span style=\"color:#7d8896;\">· %3</span><br><span style=\"font-size:15px;\">%4</span>")
				       .arg(kTipoColor[t], esc(T(kTipoKey[t])), esc(hace), esc(u8(e.aviso))));
	}

	void refresh()
	{
		const rt_ui_estado &e = Store::get()->e;
		falta->setVisible(e.filtros == 0);

		/* estado de arriba */
		QString chip, ccol;
		if (e.filtros == 0) {
			chip = T("Panel.EstadoSinFiltro");
			ccol = kGris;
		} else if (!e.vigilando) {
			chip = T(e.vigilar == RT_UI_VIGILAR_SIEMPRE ? "Panel.EstadoParado" : "Panel.EstadoEsperando");
			ccol = kGris;
		} else if (e.pausado) {
			chip = T("Panel.EstadoPausa");
			ccol = kAzul;
		} else {
			chip = T(e.prueba ? "Panel.EstadoPrueba" : "Panel.EstadoVigilando");
			ccol = e.prueba ? kAmbar : kVerde;
		}
		estado->setText(QString("<span style=\"color:%1;font-weight:700;font-size:11px;\">● %2</span>").arg(ccol, esc(chip)));
		pausa->blockSignals(true);
		pausa->setChecked(e.pausa_manual);
		pausa->blockSignals(false);
		prueba->blockSignals(true);
		prueba->setChecked(e.prueba);
		prueba->setText(T(e.prueba ? "Panel.PruebaParar" : "Panel.Prueba"));
		prueba->blockSignals(false);

		/* semaforo */
		double frac = e.silencio_max > 0 ? (double)e.silencio_s / e.silencio_max : 0;
		if (e.filtros == 0 || !e.vigilando) {
			sem->color = QColor(kGris);
			sem->frac = 0;
			sem->grande = "—";
			sem->peque = e.filtros == 0 ? T("Panel.SemSinFiltro") : T("Panel.SemEsperando");
		} else if (e.pausado) {
			sem->color = QColor(kAzul);
			sem->frac = 0;
			sem->grande = "❚❚";
			sem->peque = e.pausa_manual ? T("Panel.PausaManual")
				     : e.micro_silenciado ? T("Panel.PausaMute")
				     : e.escena_pausa ? T("Panel.PausaEscena")
							  : T("Panel.EstadoPausa");
		} else if (e.hablando) {
			sem->color = QColor(kVerde);
			sem->frac = 0;
			sem->grande = "●";
			sem->peque = T("Panel.SemHablando");
		} else {
			sem->color = QColor(!e.avisar_silencio || frac < 0.5 ? kVerde : frac < 1.0 ? kAmbar : kRojo);
			sem->frac = e.avisar_silencio ? frac : 0;
			sem->grande = mmss(e.silencio_s);
			/* suena algo pero no son palabras (tarareo, «mmm», ruido): no cuenta */
			sem->peque = e.sonando && e.palabras && e.palabras_listo ? T("Panel.SemSinPalabras")
				     : e.avisar_silencio ? QString(T("Panel.SemCallado")).arg(e.silencio_max)
							 : T("Panel.SemSinAvisoSilencio");
		}
		sem->update();
		nivel->db = e.nivel_db;
		nivel->umbral = e.umbral_db;
		nivel->voz = e.hablando;
		nivel->setVisible(e.filtros > 0);
		nivel->update();
		if (e.vigilando)
		{
			int na = e.avisos[0] + e.avisos[1] + e.avisos[2];
			datos->setText(QString(T(na == 1 ? "Panel.Datos1" : "Panel.Datos"))
					       .arg(duracion(e.duracion_s))
					       .arg(e.habla_pct)
					       .arg(na));
		}
		else if (e.filtros > 0)
			datos->setText(QString(T("Panel.Micro")).arg(esc(u8(e.fuente))));
		else
			datos->clear();

		/* pitido */
		if (e.filtros > 0 && e.pitido) {
			bool mal = e.pitido_estado != 0 && !e.pitido_forzar;
			bool mudo = e.pitido_monitor == 0;
			if (mal)
				pitido->setText(QString("<b style=\"color:%1;\">%2</b> %3")
							.arg(e.pitido_estado == 2 ? kRojo : kAmbar,
							     esc(T(e.pitido_estado == 2 ? "Panel.PitidoFuga" : "Panel.PitidoDuda")),
							     esc(T(e.pitido_estado == 2 ? "Panel.PitidoFugaAyuda"
											  : "Panel.PitidoDudaAyuda"))));
			else if (mudo)
				pitido->setText(QString("<b style=\"color:%1;\">%2</b> %3")
							.arg(kAmbar, esc(T("Panel.PitidoMudo")),
							     esc(QString(T("Panel.PitidoMudoAyuda")).arg(u8(e.fuente_avisos)))));
			else if (e.pitido_monitor == 3)
				pitido->setText(QString("<span style=\"color:%1;\">🔊</span> %2")
							.arg(kVerde, esc(QString(T("Panel.PitidoSalida"))
										 .arg(u8(e.salida_nombre)))));
			else
				pitido->setText(QString("<span style=\"color:%1;\">🔊</span> %2")
							.arg(kVerde, esc(QString(T(e.pitido_monitor == 2 ? "Panel.PitidoEmite"
													   : "Panel.PitidoOk"))
										 .arg(u8(e.fuente_avisos)))));
			pitido_card->setStyleSheet(mal || mudo ? "QFrame{background:#2a2216;border:1px solid #5c4a1f;border-radius:6px;}"
								 "QLabel,QPushButton{border:none;}"
							       : "QFrame{background:transparent;border:none;}");
			pitido->setObjectName(mal || mudo ? "" : "hint");
			pitido->setStyleSheet(mal || mudo ? "" : "QLabel{color:#7d8896;}");
			pitido_card->setVisible(true);
		} else {
			pitido_card->setVisible(false);
		}

		/* aviso nuevo: parpadea */
		if (e.aviso_seq != visto) {
			if (!primero && e.aviso_hace_s >= 0 && e.aviso_hace_s < 12) {
				fase = 0;
				parpadeo.start(500);
				QWidget *w = window();
				if (w && !w->isActiveWindow())
					QApplication::alert(w, 3000);
			}
			visto = e.aviso_seq;
		}
		primero = false;
		pinta_aviso();

		/* pendientes */
		pend_tit->setText(e.pend_total ? QString("%1 · %2").arg(T("Panel.Pendientes").toUpper()).arg(e.pend_total)
					       : T("Panel.Pendientes").toUpper());
		pend_tit->setStyleSheet(e.pend_prio ? "QLabel{color:#e9b949;}" : "");
		todo->setEnabled(e.pend_total > 0);
		QString f;
		for (int i = 0; i < e.n_pend; i++)
			f += QString("%1|%2|%3|%4|%5;").arg(e.pend[i].user).arg(e.pend[i].texto).arg(e.pend[i].espera_s / 5)
				     .arg(e.pend[i].avisado).arg(e.pend[i].prio);
		if (f != firma) {
			firma = f;
			for (QWidget *w : filas)
				w->deleteLater();
			filas.clear();
			for (int i = 0; i < e.n_pend; i++) {
				auto *row = new PendRow(e.pend[i]);
				plist->insertWidget(i, row);
				filas.push_back(row);
			}
			vacio->setVisible(e.n_pend == 0);
		}

		/* recordatorio y chat */
		QString r;
		if (e.vigilando && e.rec_falta_s >= 0)
			r = QString(T("Panel.Recordatorio")).arg(esc(u8(e.rec_texto)), duracion(e.rec_falta_s));
		if (e.avisar_chat && e.chat[0])
			r += QString("%1%2 %3").arg(r.isEmpty() ? "" : "<br>", esc(T("Panel.Chat")), esc(u8(e.chat)));
		if (e.filtros > 0) {
			QString h = e.palabras ? (e.palabras_listo ? T("Panel.HablaPalabras") : T("Panel.HablaCargando"))
					       : T("Panel.HablaSonido");
			if (e.palabras && !e.palabras_listo && (std::strstr(e.voz, "no disponible") || std::strstr(e.voz, "no se pudo")))
				h = T("Panel.HablaSinModelo");
			r += QString("%1%2 %3").arg(r.isEmpty() ? "" : "<br>", esc(T("Panel.Habla")), esc(h));
			if (e.leer_atiende)
				r += QString("<br>%1").arg(esc(T("Panel.LeerAtiende")));
		}
		if (e.modo_voz && e.voz[0])
			r += QString("%1%2 %3").arg(r.isEmpty() ? "" : "<br>", esc(T("Panel.Voz")),
						    esc(T("Panel.VozNombres")));
		rec->setText(r);
		rec->setVisible(!r.isEmpty());
	}
};

QPointer<Dock> g_dock;

/* ------------------------------------------------------------ resumen */

class Grafica : public QWidget {
public:
	const rt_ui_resumen *r = nullptr;
	Grafica()
	{
		setMinimumHeight(190);
		setMouseTracking(true);
	}

protected:
	QRectF zona() const { return QRectF(44, 16, width() - 58, height() - 60); }
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing);
		p.fillRect(rect(), QColor("#1a212b"));
		QRectF z = zona();
		p.setPen(QColor("#263041"));
		for (int k = 0; k <= 4; k++) {
			qreal y = z.bottom() - z.height() * k / 4.0;
			p.drawLine(QPointF(z.left(), y), QPointF(z.right(), y));
		}
		QFont f = font();
		f.setPixelSize(10);
		p.setFont(f);
		p.setPen(QColor(kGris));
		for (int k = 0; k <= 4; k++) {
			qreal y = z.bottom() - z.height() * k / 4.0;
			p.drawText(QRectF(0, y - 7, 38, 14), Qt::AlignRight | Qt::AlignVCenter, QString("%1 s").arg(k * 15));
		}
		if (!r || !r->hay || r->min_n <= 0) {
			p.drawText(z, Qt::AlignCenter, T("Resumen.SinDatos"));
			return;
		}
		int n = std::max(r->min_n, 10); /* con poco directo, barras de ancho normal */
		qreal bw = z.width() / n;
		int maxm = 1;
		for (int m = 0; m < r->min_n; m++)
			maxm = std::max(maxm, (int)r->msgs[m]);
		/* barras: segundos hablando por minuto */
		for (int m = 0; m < r->min_n; m++) {
			qreal h = std::min(60.f, r->habla[m]) / 60.0 * z.height();
			QColor c = r->habla[m] < 2 ? QColor(kRojo) : r->habla[m] < 12 ? QColor(kAmbar) : QColor(kAzul);
			if (r->habla[m] < 2)
				h = 3;
			p.fillRect(QRectF(z.left() + m * bw + bw * 0.12, z.bottom() - h, std::max(1.0, bw * 0.76), h), c);
		}
		/* linea: mensajes del chat */
		QPainterPath path;
		std::vector<QPointF> pts;
		for (int m = 0; m < r->min_n; m++) {
			QPointF pt(z.left() + (m + 0.5) * bw, z.bottom() - (double)r->msgs[m] / maxm * z.height() * 0.95);
			pts.push_back(pt);
			if (m == 0)
				path.moveTo(pt);
			else
				path.lineTo(pt);
		}
		p.setPen(QPen(QColor("#4fc1bb"), 2));
		p.setBrush(Qt::NoBrush);
		p.drawPath(path);
		if (r->min_n <= 60) {
			p.setBrush(QColor("#4fc1bb"));
			for (const QPointF &pt : pts)
				p.drawEllipse(pt, 2.5, 2.5);
		}
		/* avisos: rombos arriba */
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(kRojo));
		for (int m = 0; m < r->min_n; m++)
			if (r->avisos[m]) {
				QPointF c(z.left() + (m + 0.5) * bw, z.top() - 6);
				QPolygonF d;
				d << c + QPointF(0, -4) << c + QPointF(4, 0) << c + QPointF(0, 4) << c + QPointF(-4, 0);
				p.drawPolygon(d);
			}
		/* eje de minutos */
		p.setPen(QColor(kGris));
		int paso = n <= 10 ? 1 : n <= 30 ? 5 : n <= 90 ? 10 : n <= 240 ? 30 : 60;
		for (int m = 0; m <= n; m += paso) {
			qreal x = z.left() + m * bw;
			p.drawLine(QPointF(x, z.bottom()), QPointF(x, z.bottom() + 4));
			p.drawText(QRectF(x - 30, z.bottom() + 5, 60, 14), Qt::AlignCenter,
				   m >= 60 ? QString("%1h%2").arg(m / 60).arg(m % 60, 2, 10, QChar('0')) : QString("%1'").arg(m));
		}
		/* leyenda */
		int lx = (int)z.left();
		int ly = height() - 12;
		auto leyenda = [&](QColor c, const QString &t, bool linea) {
			p.setPen(Qt::NoPen);
			p.setBrush(c);
			if (linea)
				p.fillRect(QRectF(lx, ly - 1, 12, 3), c);
			else
				p.drawRect(QRectF(lx, ly - 5, 10, 10));
			p.setPen(QColor("#b6c2cf"));
			p.drawText(QPointF(lx + 15, ly + 4), t);
			lx += 15 + p.fontMetrics().horizontalAdvance(t) + 16;
		};
		leyenda(QColor(kAzul), T("Resumen.LeyendaHabla"), false);
		leyenda(QColor(kAmbar), T("Resumen.LeyendaPoca"), false);
		leyenda(QColor(kRojo), T("Resumen.LeyendaCallado"), false);
		leyenda(QColor("#4fc1bb"), T("Resumen.LeyendaChat"), true);
		p.setBrush(QColor(kRojo));
		p.setPen(Qt::NoPen);
		QPointF c(lx + 4, ly);
		QPolygonF d;
		d << c + QPointF(0, -4) << c + QPointF(4, 0) << c + QPointF(0, 4) << c + QPointF(-4, 0);
		p.drawPolygon(d);
		p.setPen(QColor("#b6c2cf"));
		p.drawText(QPointF(lx + 12, ly + 4), T("Resumen.LeyendaAviso"));
	}
	void mouseMoveEvent(QMouseEvent *ev) override
	{
		if (!r || !r->hay || r->min_n <= 0)
			return;
		QRectF z = zona();
		qreal x = ev->position().x();
		if (x < z.left() || x > z.right()) {
			QToolTip::hideText();
			return;
		}
		int m = std::min(r->min_n - 1, std::max(0, (int)((x - z.left()) / (z.width() / r->min_n))));
		QToolTip::showText(ev->globalPosition().toPoint(),
				   QString(T("Resumen.Tooltip")).arg(m).arg((int)std::lround(r->habla[m])).arg(r->msgs[m]).arg(r->avisos[m]),
				   this);
	}
};

class ResumenWindow : public QWidget {
public:
	ResumenWindow() : QWidget(nullptr, Qt::Window)
	{
		setAttribute(Qt::WA_DeleteOnClose, false);
		setWindowTitle(T("Resumen.Titulo"));
		setStyleSheet(kSheet);
		resize(820, 640);
		data = std::make_unique<rt_ui_resumen>();
		auto *v = new QVBoxLayout(this);
		v->setContentsMargins(14, 12, 14, 12);
		v->setSpacing(10);
		auto *head = new QHBoxLayout();
		head->addWidget(new QLabel(logo_html(18)));
		auto *t = new QLabel(QString("<span style=\"font-size:15px;font-weight:700;\">%1</span>").arg(esc(T("Resumen.Titulo"))));
		head->addWidget(t);
		head->addStretch(1);
		lista = new QComboBox();
		lista->setMinimumWidth(220);
		head->addWidget(lista);
		v->addLayout(head);
		graf = new Grafica();
		graf->r = data.get();
		v->addWidget(graf, 2);
		texto = new QPlainTextEdit();
		texto->setReadOnly(true);
		QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
		texto->setFont(mono);
		v->addWidget(texto, 3);
		auto *bh = new QHBoxLayout();
		auto_ = new QCheckBox(T("Resumen.Auto"));
		bh->addWidget(auto_);
		bh->addStretch(1);
		auto *carpeta = new QPushButton(T("Resumen.Carpeta"));
		auto *copiar = new QPushButton(T("Resumen.Copiar"));
		auto *cerrar = new QPushButton(T("Resumen.Cerrar"));
		cerrar->setObjectName("primary");
		bh->addWidget(carpeta);
		bh->addWidget(copiar);
		bh->addWidget(cerrar);
		v->addLayout(bh);
		auto *pie = new QLabel(u8(A->footer()));
		pie->setObjectName("hint");
		v->addWidget(pie);

		connect(lista, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) { carga(); });
		connect(auto_, &QCheckBox::toggled, this, [](bool on) { A->set_resumen_auto(on); });
		connect(carpeta, &QPushButton::clicked, this, []() {
			char d[1024];
			if (A->carpeta_resumenes(d, sizeof(d)))
				QDesktopServices::openUrl(QUrl::fromLocalFile(u8(d)));
		});
		connect(copiar, &QPushButton::clicked, this, [this]() { QApplication::clipboard()->setText(texto->toPlainText()); });
		connect(cerrar, &QPushButton::clicked, this, [this]() { close(); });
		connect(&vivo, &QTimer::timeout, this, [this]() {
			if (isVisible() && lista->currentData().toInt() == -1 && (data->en_curso || !data->hay))
				carga();
		});
		vivo.start(5000);
	}
	void abre(int i)
	{
		lista->blockSignals(true);
		lista->clear();
		int n = A->resumenes();
		lista->addItem(T("Resumen.Ultimo"), -1);
		for (int k = 0; k < n; k++) {
			char nom[96];
			if (A->resumen_nombre(k, nom, sizeof(nom)))
				lista->addItem(u8(nom), k);
		}
		int idx = lista->findData(i);
		lista->setCurrentIndex(idx < 0 ? 0 : idx);
		lista->blockSignals(false);
		auto_->blockSignals(true);
		rt_ui_estado e{};
		A->estado(&e);
		auto_->setChecked(e.resumen_auto);
		auto_->setEnabled(e.filtros > 0);
		auto_->blockSignals(false);
		carga();
	}

private:
	std::unique_ptr<rt_ui_resumen> data;
	QComboBox *lista;
	Grafica *graf;
	QPlainTextEdit *texto;
	QCheckBox *auto_;
	QTimer vivo;
	void carga()
	{
		int i = lista->currentData().toInt();
		bool ok = A->resumen(i, data.get());
		if (!ok && i == -1 && lista->count() > 1 && !isVisible()) {
			/* nada en memoria (OBS recien abierto): el ultimo guardado */
			lista->setCurrentIndex(1);
			return;
		}
		if (!ok)
			data->hay = false;
		texto->setPlainText(ok ? u8(data->texto) : T("Resumen.Vacio"));
		graf->update();
	}
};

QPointer<ResumenWindow> g_resumen;

void open_resumen(int i)
{
	if (!g_resumen)
		g_resumen = new ResumenWindow();
	g_resumen->abre(i);
	g_resumen->show();
	if (g_resumen->isMinimized())
		g_resumen->showNormal();
	g_resumen->raise();
	g_resumen->activateWindow();
}

} // namespace

extern "C" RT_PANEL_API void *rt_dock_create(int abi, const struct rt_core_api *api)
{
	if (abi != RT_UI_ABI || !api || api->abi != RT_UI_ABI || !qApp)
		return nullptr;
	A = api;
	g_dock = new Dock();
	return g_dock.data();
}

extern "C" RT_PANEL_API void rt_dock_show(void)
{
	if (!g_dock)
		return;
	for (QWidget *w = g_dock->parentWidget(); w; w = w->parentWidget()) {
		if (auto *d = qobject_cast<QDockWidget *>(w)) {
			if (d->isFloating() && !d->isVisible()) {
				/* flotando a la derecha de OBS, con tamaño para verlo todo */
				QWidget *mw = d->parentWidget() ? d->parentWidget()->window() : nullptr;
				d->resize(370, 720);
				if (mw) {
					QRect g = mw->frameGeometry();
					d->move(std::max(g.left(), g.right() - 390), g.top() + 60);
				}
			}
			d->setVisible(true);
			d->raise();
			return;
		}
	}
	g_dock->show();
}

extern "C" RT_PANEL_API int rt_resumen_show(int abi, const struct rt_core_api *api, int i)
{
	if (abi != RT_UI_ABI || !api || api->abi != RT_UI_ABI || !qApp)
		return 0;
	A = api;
	open_resumen(i);
	return 1;
}

extern "C" RT_PANEL_API int rt_cascos_show(int abi, const struct rt_core_api *api)
{
	if (abi != RT_UI_ABI || !api || api->abi != RT_UI_ABI || !qApp)
		return 0;
	A = api;
	open_cascos();
	return 1;
}

extern "C" RT_PANEL_API void rt_panel_close(void)
{
	Store::get()->stop();
	if (g_cascos) {
		g_cascos->hide();
		delete g_cascos.data();
	}
	if (g_resumen) {
		g_resumen->hide();
		delete g_resumen.data();
	}
}
