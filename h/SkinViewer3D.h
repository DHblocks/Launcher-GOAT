#ifndef SKINVIEWER3D_H
#define SKINVIEWER3D_H

#include <QOpenGLWidget>
#include <QOpenGLFunctions>
#include <QPixmap>
#include <QPoint>
#include <QTimer>

// Visualizador 3D interativo de skins do Minecraft usando OpenGL
// - Renderiza cabeça, corpo, braços e pernas como geometria de caixas (box geometry)
// - UV-mapping a partir do layout padrão 64x64 do Minecraft
// - Arraste com o mouse para girar o modelo
// - Auto-spin suave ao iniciar
class SkinViewer3D : public QOpenGLWidget, protected QOpenGLFunctions {
    Q_OBJECT

public:
    explicit SkinViewer3D(QWidget *parent = nullptr);
    ~SkinViewer3D() override = default;

    // Define a imagem da skin (PNG 64x64 padrão do Minecraft)
    void setSkinImage(const QString &imagePath);
    void setSkinPixmap(const QPixmap &pix);

    QSize sizeHint() const override { return QSize(200, 320); }
    QSize minimumSizeHint() const override { return QSize(140, 200); }

protected:
    void initializeGL() override;
    void resizeGL(int w, int h) override;
    void paintGL() override;

    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private slots:
    void onAutoSpin();

private:
    // Textura OpenGL
    GLuint m_textureId = 0;
    QImage m_skinImage;
    bool m_textureReady = false;

    // Rotação e câmera
    float m_rotY = 25.0f;   // rotação horizontal (mouse)
    float m_rotX = -10.0f;  // rotação vertical (mouse)
    float m_zoom = 1.0f;
    QPoint m_lastMousePos;
    bool m_dragging = false;

    // Auto-spin
    QTimer *m_spinTimer = nullptr;
    bool m_userInteracted = false;

    void uploadTexture();

    // Renderização de partes do corpo
    // Cada parte é descrita por uma caixa: posição, dimensões e offset UV no atlas 64x64
    void drawBox(float x, float y, float z,
                 float w, float h, float d,
                 // offsets UV no mapa de skin para cada face (em pixels, base 64x64)
                 // Ordem: frente, trás, esquerda, direita, topo, base
                 int uvFront[2], int uvBack[2], int uvLeft[2], int uvRight[2],
                 int uvTop[2], int uvBottom[2],
                 int faceW, int faceH, int faceD);

    void drawSkinned();
};

#endif // SKINVIEWER3D_H

