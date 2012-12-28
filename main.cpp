#include <iostream>

#include "gg.h"
using namespace gg;

/*
** シェーダ
*/
#include "GgSimpleShader.h"

/*
** トラックボール処理
*/
static GgTrackball tb;

/*
** 変換行列
*/
static GgMatrix mv;     // 視野変換行列
static GgMatrix mp;     // 投影変換行列
static GgMatrix mt;     // 平行移動
static GgMatrix ms;     // スケーリング

/*
** メッシュ
*/
#define MESHWIDTH 2.0f  // メッシュの幅
#define MESHHEIGHT 1.5f // メッシュの高さ
#define MESHSLICES 640  // メッシュの幅方向の頂点数
#define MESHSTACKS 480  // メッシュの高さ方向の頂点数
static GgElements *mesh = 0;

/*
** 変位テクスチャ
*/
#define TEXWIDTH 1024
#define TEXHEIGHT 512
static GLfloat depth[MESHSLICES * MESHSTACKS];
static GLuint displace;

/*
** 後処理
*/
static void leave(void)
{
  delete mesh->getShader();
  delete mesh;
}

/*
** 前処理
*/
static void init(void)
{
  // ゲームグラフィックス特論の都合にもとづく初期化
  ggInit();
  
  // (0, 0)-(1, 1) の正方形を (MESHSLICES - 1) * (MESHSTACKS - 1) に分割したメッシュの作成
  GLuint nv = MESHSLICES * MESHSTACKS, nf = (MESHSLICES - 1) * (MESHSTACKS - 1) * 2;
  GLfloat (*vert)[3] = new GLfloat[nv][3];
  GLfloat (*norm)[3] = new GLfloat[nv][3];
  GLuint (*face)[3] = new GLuint[nf][3];

  // メッシュを構成する各ポリゴンの頂点位置の算出
  for (GLuint j = 0; j < MESHSTACKS; ++j)
  {
    GLfloat y = (GLfloat)j / (GLfloat)(MESHSTACKS - 1);

    for (GLuint i = 0; i < MESHSLICES; ++i)
    {
      GLfloat x = (GLfloat)i / (GLfloat)(MESHSLICES - 1);
      GLuint k = MESHSLICES * j + i;
      vert[k][0] = x;
      vert[k][1] = y;
      vert[k][2] = 0.0;
      norm[k][0] = 0.0f;
      norm[k][1] = 0.0f;
      norm[k][2] = 1.0f;
    }
  }

  // メッシュを構成する各ポリゴンに頂点インデックスを設定
  nf = 0;
  for (GLuint j = 0; j < MESHSTACKS - 1; ++j)
  {
    for (GLuint i = 0; i < MESHSLICES - 1; ++i)
    {
      GLuint k = MESHSLICES * j + i;
      face[nf][0] = k;
      face[nf][1] = k + MESHSLICES;
      face[nf][2] = k + MESHSLICES + 1;
      ++nf;
      face[nf][0] = k;
      face[nf][1] = k + MESHSLICES + 1;
      face[nf][2] = k + 1;
      ++nf;
    }
  }

  // メッシュデータの生成
  mesh = new GgElements(nv, vert, norm, nf, face);

  // シェーダプログラムの読み込み
  GgSimpleShader *simple = new GgSimpleShader("simple.vert", "simple.frag");

  // 光源
  simple->setLightPosition(3.0f, 4.0f, 5.0f);
  simple->setLightAmbient(0.2f, 0.2f, 0.2f);
  simple->setLightDiffuse(1.0f, 1.0f, 1.0f);
  simple->setLightSpecular(1.0f, 1.0f, 1.0f);

  // 材質
  simple->setMaterialAmbient(0.8f, 0.6f, 0.6f);
  simple->setMaterialDiffuse(0.8f, 0.6f, 0.6f);
  simple->setMaterialSpecular(0.2f, 0.2f, 0.2f);
  simple->setMaterialShininess(50.0f);

  // メッシュデータにシェーダを結合する
  mesh->attachShader(simple);
  
  // 変位テクスチャ
  for (GLuint j = 0; j < MESHSTACKS; ++j)
  {
    GLfloat y = ((GLfloat)j / (GLfloat)(MESHSTACKS - 1) - 0.5f) * MESHHEIGHT / MESHWIDTH;

    for (GLuint i = 0; i < MESHSLICES; ++i)
    {
      GLfloat x = (GLfloat)i / (GLfloat)(MESHSLICES - 1) - 0.5f;
      depth[MESHSLICES * j + i] = exp(-20.0f * (x * x + y * y));
    }
  }
  glGenTextures(1, &displace);
  glBindTexture(GL_TEXTURE_2D, displace);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, TEXWIDTH, TEXHEIGHT, 0, GL_RED, GL_FLOAT, 0);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glBindTexture(GL_TEXTURE_2D, 0);

  // 視野変換行列
  mv.loadLookat(0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f);
  
  // 平行移動
  mt.loadIdentity();

  // スケーリング
  ms.loadScale(MESHWIDTH, MESHHEIGHT, 1.0f);
  ms.translate(-0.5f, -0.5f, 0.0f);
  
  // 初期設定
  glDisable(GL_CULL_FACE);
  glEnable(GL_DEPTH_TEST);
  
  // 後始末
  atexit(leave);
}

/*
** ウィンドウのリサイズ
*/
static void GLFWCALL resize(int w, int h)
{
  // ウィンドウ全体に表示
  glViewport(0, 0, w, h);
  
  // 投影変換行列
  mp.loadPerspective(0.6f, (GLfloat)w / (GLfloat)h, 1.0f, 10.0f);

  // トラックボールする範囲
  tb.region(w, h);
}

/*
** メインプログラム
*/
int main(int argc, const char * argv[])
{
  // GLFW を初期化する
  if (!glfwInit())
  {
    // 初期化に失敗した
    std::cerr << "Can't initialize GLFW." << std::endl;
    exit(EXIT_FAILURE);
  }

  // OpenGL Version 3.1 を指定する
  glfwOpenWindowHint(GLFW_OPENGL_VERSION_MAJOR, 3);
  glfwOpenWindowHint(GLFW_OPENGL_VERSION_MINOR, 1);

  // GLFW のウィンドウを開く
  if (!glfwOpenWindow(0, 0, 0, 0, 0, 0, 0, 0, GLFW_WINDOW))
  {
    // ウィンドウが開けなかった
    std::cerr << "Can't open GLFW window." << std::endl;
    exit(EXIT_FAILURE);
  }

  // 補助プログラムの初期化
  ggInit();

  // 開いたウィンドウに対する設定
  glfwSwapInterval(1);
  glfwSetWindowTitle("4D Sensor Sample");
  glfwSetWindowSizeCallback(resize);

  // OpenGL の初期設定
  init();

  // マウスボタンの状態
  bool mouse_r = false;

  // ドラッグ位置
  GLfloat x = 0.0f, y = 0.0f;

  // マウスホイールの値のリセット
  glfwSetMouseWheel(0);

  // マウス位置の初期値
  int x0, y0;
  glfwGetMousePos(&x0, &y0);

  // 図形を表示する
  while (glfwGetWindowParam(GLFW_OPENED) && !glfwGetKey(GLFW_KEY_ESC))
  {
    // マウスの現在位置
    int x1, y1;
    glfwGetMousePos(&x1, &y1);

    // マウスホイールの値
    GLfloat z = (GLfloat)glfwGetMouseWheel() * 0.1f;

    // ウィンドウのサイズ
    int w, h;
    glfwGetWindowSize(&w, &h);

    // 左マウスボタン操作
    if (glfwGetMouseButton(GLFW_MOUSE_BUTTON_LEFT))
    {
      // マウスの前フレームの位置からの増分をドラッグ位置に加算
      x += 2.0f * (GLfloat)(x1 - x0) / (GLfloat)w;
      y -= 2.0f * (GLfloat)(y1 - y0) / (GLfloat)h;
    }
    // マウスの現フレームでの位置を保存
    x0 = x1;
    y0 = y1;
    // 変換行列に平行移動量を設定
    mt.loadTranslate(x, y, z);

    // 右マウスボタン操作
    if (glfwGetMouseButton(GLFW_MOUSE_BUTTON_RIGHT))
    {
      if (mouse_r)
      {
        // 右ボタンドラッグ
        tb.motion(x1, y1);
      }
      else
      {
        // 右ボタン押下
        tb.start(x1, y1);
        mouse_r = true;
      }
    }
    else
    {
      if (mouse_r)
      {
        // 右ボタン解放
        tb.stop(x1, y1);
        mouse_r = false;
      }
    }

    // 画面クリア
    glClearColor(0.1f, 0.3f, 0.5f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // カラーバッファへのレンダリング
    dynamic_cast<GgSimpleShader *>(mesh->getShader())->loadMatrix(mp, mv * mt * tb.get() * ms);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, displace);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, MESHSLICES, MESHSTACKS, GL_RED, GL_FLOAT, depth);
    mesh->draw();
    glBindTexture(GL_TEXTURE_2D, 0);

    // ダブルバッファリング
    glfwSwapBuffers();

    // 次のイベントを待つ
    glfwWaitEvents();
  }

  return EXIT_SUCCESS;
}
