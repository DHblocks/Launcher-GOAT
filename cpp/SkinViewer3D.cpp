#include "SkinViewer3D.h"

#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>
#include <QOpenGLContext>
#include <QTimer>
#include <cmath>

// ============================================================
// Helpers internos
// ============================================================

// UV normalizado: converte pixel → [0,1] no atlas 64x64
static inline float ux(float px) { return px / 64.0f; }
static inline float uy(float py) { return py / 64.0f; }

// Emite um vértice com textura + posição
#define TV(u,v, x,y,z) do { glTexCoord2f(u,v); glVertex3f(x,y,z); } while(0)

// ============================================================
// drawPart: desenha uma caixa com UV-mapping do atlas de skin
//
//  cx,cy,cz  = centro da caixa no espaço 3D
//  hw,hh,hd  = metade das dimensões (half-extent)
//  pu,pv     = canto superior-esquerdo do "cross" no atlas (pixels)
//  fw,fh,fd  = largura/altura/profundidade em pixels no atlas
//
// Layout do "cross" no atlas Minecraft (origem em pu,pv):
//
//   col:   [0..fd)       [fd..fd+fw)       [fd+fw..fd+fw+fd)   [fd+fw+fd..2*fd+2*fw)
//   row0:  (unused)         TOP                  BOTTOM
//   row1:  LEFT             FRONT                RIGHT               BACK
//
// ============================================================
static void drawPart(float cx, float cy, float cz,
                     float hw, float hh, float hd,
                     float pu, float pv,
                     float fw, float fh, float fd)
{
    // cantos 3D
    float x0=cx-hw, x1=cx+hw;
    float y0=cy-hh, y1=cy+hh;
    float z0=cz-hd, z1=cz+hd;

    // U-ranges para cada face
    float uLeft0  = ux(pu),             uLeft1  = ux(pu+fd);
    float uFront0 = ux(pu+fd),          uFront1 = ux(pu+fd+fw);
    float uRight0 = ux(pu+fd+fw),       uRight1 = ux(pu+fd+fw+fd);
    float uBack0  = ux(pu+fd+fw+fd),    uBack1  = ux(pu+fd+fw+fd+fw);
    float uTop0   = ux(pu+fd),          uTop1   = ux(pu+fd+fw);
    float uBot0   = ux(pu+fd+fw),       uBot1   = ux(pu+fd+fw+fw);

    // V-ranges
    float vTop0   = uy(pv),             vTop1   = uy(pv+fd);
    float vSide0  = uy(pv+fd),          vSide1  = uy(pv+fd+fh);

    glBegin(GL_QUADS);

    // FRENTE (+Z)
    glNormal3f(0,0,1);
    TV(uFront0,vSide0, x0,y1,z1); TV(uFront1,vSide0, x1,y1,z1);
    TV(uFront1,vSide1, x1,y0,z1); TV(uFront0,vSide1, x0,y0,z1);

    // TRÁS (-Z)
    glNormal3f(0,0,-1);
    TV(uBack0,vSide0, x1,y1,z0); TV(uBack1,vSide0, x0,y1,z0);
    TV(uBack1,vSide1, x0,y0,z0); TV(uBack0,vSide1, x1,y0,z0);

    // ESQUERDA (-X)
    glNormal3f(-1,0,0);
    TV(uLeft0,vSide0, x0,y1,z0); TV(uLeft1,vSide0, x0,y1,z1);
    TV(uLeft1,vSide1, x0,y0,z1); TV(uLeft0,vSide1, x0,y0,z0);

    // DIREITA (+X)
    glNormal3f(1,0,0);
    TV(uRight0,vSide0, x1,y1,z1); TV(uRight1,vSide0, x1,y1,z0);
    TV(uRight1,vSide1, x1,y0,z0); TV(uRight0,vSide1, x1,y0,z1);

    // TOPO (+Y)
    glNormal3f(0,1,0);
    TV(uTop0,vTop0, x0,y1,z0); TV(uTop1,vTop0, x1,y1,z0);
    TV(uTop1,vTop1, x1,y1,z1); TV(uTop0,vTop1, x0,y1,z1);

    // BASE (-Y)
    glNormal3f(0,-1,0);
    TV(uBot0,vTop0, x0,y0,z1); TV(uBot1,vTop0, x1,y0,z1);
    TV(uBot1,vTop1, x1,y0,z0); TV(uBot0,vTop1, x0,y0,z0);

    glEnd();
}

#undef TV

// ============================================================
// Implementação da classe
// ============================================================

SkinViewer3D::SkinViewer3D(QWidget *parent)
    : QOpenGLWidget(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::OpenHandCursor);

    m_spinTimer = new QTimer(this);
    m_spinTimer->setInterval(30); // ~33 fps
    connect(m_spinTimer, &QTimer::timeout, this, &SkinViewer3D::onAutoSpin);
    m_spinTimer->start();
}

void SkinViewer3D::setSkinImage(const QString &imagePath) {
    QImage img;
    if (!imagePath.isEmpty())
        img.load(imagePath);
    if (img.isNull())
        img.load(":/images/logo.png");
    setSkinPixmap(QPixmap::fromImage(img));
}

void SkinViewer3D::setSkinPixmap(const QPixmap &pix) {
    QImage image = pix.toImage().convertToFormat(QImage::Format_RGBA8888);

    if (image.width() > 0 && image.height() > 0 && image.width() == image.height() * 2) {
        // Skins antigas usam atlas 64x32. Converte para 64x64 e duplica
        // os membros direitos espelhados nas posiÃ§Ãµes dos membros esquerdos.
        const QImage legacyAtlas = image.scaled(64, 32, Qt::IgnoreAspectRatio, Qt::FastTransformation);
        QImage normalized(64, 64, QImage::Format_RGBA8888);
        normalized.fill(Qt::transparent);
        {
            QPainter painter(&normalized);
            painter.drawImage(0, 0, legacyAtlas);
            painter.save();
            painter.translate(48, 48);
            painter.scale(-1, 1);
            painter.drawImage(0, 0, legacyAtlas.copy(40, 16, 16, 16));
            painter.restore();

            painter.save();
            painter.translate(32, 48);
            painter.scale(-1, 1);
            painter.drawImage(0, 0, legacyAtlas.copy(0, 16, 16, 16));
            painter.restore();
        }
        image = normalized;
    } else if (image.size() != QSize(64, 64)) {
        // Skins em alta resoluÃ§Ã£o sÃ£o reduzidas sem interpolar pixels.
        image = image.scaled(64, 64, Qt::IgnoreAspectRatio, Qt::FastTransformation);
    }

    // As coordenadas UV usam y=0 no topo do atlas, igual Ã  origem do PNG.
    m_skinImage = image;
    m_textureReady = false;
    if (isValid()) {
        makeCurrent();
        uploadTexture();
        doneCurrent();
    }
    update();
}

void SkinViewer3D::initializeGL() {
    initializeOpenGLFunctions();

    glClearColor(0.035f, 0.07f, 0.078f, 0.0f);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glGenTextures(1, &m_textureId);

    if (!m_skinImage.isNull()) {
        uploadTexture();
    }
}

void SkinViewer3D::uploadTexture() {
    if (m_skinImage.isNull()) return;
    glBindTexture(GL_TEXTURE_2D, m_textureId);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA,
                 m_skinImage.width(), m_skinImage.height(),
                 0, GL_RGBA, GL_UNSIGNED_BYTE,
                 m_skinImage.constBits());
    m_textureReady = true;
}

void SkinViewer3D::resizeGL(int w, int h) {
    if (h == 0) h = 1;
    glViewport(0, 0, w, h);

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();

    const float fovY   = 45.0f * float(M_PI) / 180.0f;
    const float aspect = float(w) / float(h);
    const float nearZ  = 0.1f, farZ = 200.0f;
    const float top    = nearZ * tanf(fovY / 2.0f);
    const float right  = top * aspect;
    glFrustum(double(-right), double(right),
              double(-top),   double(top),
              double(nearZ),  double(farZ));

    glMatrixMode(GL_MODELVIEW);
}

void SkinViewer3D::paintGL() {
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    // Câmera recuada e levemente acima do centro
    glTranslatef(0.0f, 0.3f * m_zoom, -8.0f * m_zoom);
    glRotatef(m_rotX, 1.0f, 0.0f, 0.0f);
    glRotatef(m_rotY, 0.0f, 1.0f, 0.0f);

    // Iluminação (fixed-pipeline GL 1.x)
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    static const GLfloat lightPos[]  = { 4.0f, 8.0f, 6.0f, 1.0f };
    static const GLfloat ambLight[]  = { 0.35f, 0.40f, 0.35f, 1.0f };
    static const GLfloat diffLight[] = { 1.0f,  1.0f,  0.95f, 1.0f };
    glLightfv(GL_LIGHT0, GL_POSITION, lightPos);
    glLightfv(GL_LIGHT0, GL_AMBIENT,  ambLight);
    glLightfv(GL_LIGHT0, GL_DIFFUSE,  diffLight);
    static const GLfloat white[] = { 1,1,1,1 };
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE, white);

    if (m_textureReady) {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, m_textureId);
        drawSkinned();
        glDisable(GL_TEXTURE_2D);
    }

    glDisable(GL_LIGHTING);
}

void SkinViewer3D::drawSkinned() {
    // Escala: 1 pixel de skin = S unidades GL
    const float S = 0.175f;

    // Dimensões das partes (em half-extents de GL units)
    const float hw = 4*S, hh_head = 4*S, hd_head = 4*S; // cabeça  8x8x8
    const float hh_body = 6*S, hd_body = 2*S;            // corpo  8x12x4
    const float hw_arm = 2*S, hh_arm = 6*S, hd_arm = 2*S;// braço  4x12x4
    const float hw_leg = 2*S, hh_leg = 6*S, hd_leg = 2*S;// perna  4x12x4

    // Altura total: cabeça(8) + corpo(12) + perna(12) = 32 pixels
    const float totalH = (8 + 12 + 12) * S;
    const float baseY  = -totalH / 2.0f;

    // Centros Y (de baixo pra cima)
    const float legCY  = baseY + hh_leg;
    const float bodyCY = legCY + hh_leg + hh_body;
    const float headCY = bodyCY + hh_body + hh_head;

    // ─── CABEÇA ─── atlas offset: (0,0), face=8x8, depth=8
    drawPart(0, headCY, 0,
             hw, hh_head, hd_head,
             0, 0,    8, 8, 8);

    // ─── CORPO ─── atlas offset: (16,16), face=8x12, depth=4
    drawPart(0, bodyCY, 0,
             hw, hh_body, hd_body,
             16, 16,  8, 12, 4);

    // ─── BRAÇO DIREITO (−X) ─── atlas offset: (40,16) (layout clássico)
    float armXR = -(hw + hw_arm);
    drawPart(armXR, bodyCY, 0,
             hw_arm, hh_arm, hd_arm,
             40, 16,  4, 12, 4);

    // ─── BRAÇO ESQUERDO (+X) ─── atlas offset: (32,48) (skins modernas 64x64)
    float armXL = hw + hw_arm;
    drawPart(armXL, bodyCY, 0,
             hw_arm, hh_arm, hd_arm,
             32, 48,  4, 12, 4);

    // ─── PERNA DIREITA (−X) ─── atlas offset: (0,16)
    float legXR = -hw_leg;
    drawPart(legXR, legCY, 0,
             hw_leg, hh_leg, hd_leg,
             0, 16,   4, 12, 4);

    // ─── PERNA ESQUERDA (+X) ─── atlas offset: (16,48) (skins modernas)
    float legXL = hw_leg;
    drawPart(legXL, legCY, 0,
             hw_leg, hh_leg, hd_leg,
             16, 48,  4, 12, 4);
}

void SkinViewer3D::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        m_lastMousePos = event->pos();
        m_dragging = true;
        m_userInteracted = true;
        m_spinTimer->stop();
        setCursor(Qt::ClosedHandCursor);
        event->accept();
    }
}

void SkinViewer3D::mouseMoveEvent(QMouseEvent *event) {
    if (!m_dragging) return;
    const QPoint delta = event->pos() - m_lastMousePos;
    m_rotY += float(delta.x()) * 0.8f;
    m_rotX += float(delta.y()) * 0.5f;
    if (m_rotX >  60.0f) m_rotX =  60.0f;
    if (m_rotX < -60.0f) m_rotX = -60.0f;
    m_lastMousePos = event->pos();
    update();
    event->accept();
}

void SkinViewer3D::mouseReleaseEvent(QMouseEvent *event) {
    m_dragging = false;
    setCursor(Qt::OpenHandCursor);
    // Volta a girar suavemente após 2,5 s sem tocar
    QTimer::singleShot(2500, this, [this]() {
        if (!m_dragging)
            m_spinTimer->start();
    });
    event->accept();
}

void SkinViewer3D::wheelEvent(QWheelEvent *event) {
    const float delta = float(event->angleDelta().y()) / 120.0f;
    m_zoom -= delta * 0.1f;
    m_zoom = std::max(0.5f, std::min(m_zoom, 3.0f));
    update();
    event->accept();
}

void SkinViewer3D::onAutoSpin() {
    m_rotY += 0.55f;
    update();
}

