#pragma once

#ifdef MUXXX_USE_QOPENGL
#include <QOpenGLShaderProgram>
#else
#include <QGLShaderProgram>
#endif

#include "util/class.h"

namespace muxxx {
class Shader;
}

class muxxx::Shader
#ifdef MUXXX_USE_QOPENGL
        : public QOpenGLShaderProgram {
#else
        : public QGLShaderProgram {
#endif
  public:
    Shader();
    ~Shader();

  protected:
    void load(const QString& fragmentShader, const QString& vertexShader);

  private:
    DISALLOW_COPY_AND_ASSIGN(Shader)
};
