#include <iostream>

#include "gg.h"
using namespace gg;

/*
** トラックボール処理
*/
static GgTrackball tb;

/*
** 変換行列
*/
static GgMatrix mv;   // 視野変換行列
static GgMatrix mp;   // 投影変換行列
static GgMatrix mt;   // 平行移動

/*
** シェーダ
*/
#include "GgSimpleShader.h"
static GgSimpleShader *simple = 0;

/*
** OBJ ファイル
*/
static GgTriangles *model = 0;

/*
** 後処理
*/
static void leave(void)
{
  delete model->getShader();
  delete model;
}

/*
** 前処理
*/
static void init(void)
{
  // ゲームグラフィックス特論の都合にもとづく初期化
  ggInit();
  
  // Pass 1 シェーダプログラムの読み込み
  simple = new GgSimpleShader("simple.vert", "simple.frag");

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
  
  // OBJ ファイルの読み込み
  model = ggObjArray("model.dat");
  model->attachShader(simple);
  
  // 視野変換行列
  mv.loadLookat(0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f);
  
  // 平行移動
  mt.loadIdentity();
  
  // 初期設定
  glEnable(GL_CULL_FACE);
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

  // マウス位置の初期値
  GLfloat x = 0.0f, y = 0.0f;
  int x0, y0;
  glfwGetMousePos(&x0, &y0);

  // マウスホイールの状態
  glfwSetMouseWheel(0);

  // 図形を表示する
  while (glfwGetWindowParam(GLFW_OPENED) && !glfwGetKey(GLFW_KEY_ESC))
  {
    // マウスの現在位置
    int x1, y1, w, h;
    glfwGetMousePos(&x1, &y1);
    glfwGetWindowSize(&w, &h);
    GLfloat z = (GLfloat)glfwGetMouseWheel() * 0.1f;

    // 左マウスボタン操作
    if (glfwGetMouseButton(GLFW_MOUSE_BUTTON_LEFT))
    {
      x += 2.0f * (GLfloat)(x1 - x0) / (GLfloat)w;
      y -= 2.0f * (GLfloat)(y1 - y0) / (GLfloat)h;
    }
    x0 = x1;
    y0 = y1;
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
    simple->loadMatrix(mp, mv * mt * tb.get());
    model->draw();

    // ダブルバッファリング
    glfwSwapBuffers();

    // 次のイベントを待つ
    glfwWaitEvents();
  }

  return EXIT_SUCCESS;
}
