#include <windows.h>
#include <cstdlib>
#include <cstdarg>
#include <cmath>
#include <iostream>

#include "gg.h"
using namespace gg;

#define STEREO 1
#if STEREO
/*
** マスク用の変数の宣言
*/
static GLfloat parallax = 0.02f;
#define WINDOWSCALE 0.00003f
#define PARALLAXSTEP 0.001f
#endif

#define FBO 0
#if FBO
static int winW, winH;
#endif


/*
** トラックボール処理
*/
static GgTrackball tb;

/*
** 投影変換行列
*/
static GgMatrix mp;

/*
** メッシュ
*/
#define MESHWIDTH 2.0f  // メッシュの幅
#define MESHHEIGHT 1.5f // メッシュの高さ
#define MESHSLICES 640  // メッシュの幅方向の頂点数
#define MESHSTACKS 480  // メッシュの高さ方向の頂点数
#define MEMSIZE (MESHSLICES * MESHSTACKS * sizeof (float))
static GgElements *mesh = 0;

/*
** 共有メモリ
*/
static const LPCTSTR strMutexName = L"4DSENSOR_MUTEX";
static const LPCTSTR strShareName = L"4DSENSOR_SHAREDMEM";
static HANDLE hShare;
static float *depth;

/*
** 変位テクスチャ
*/
#define TEXWIDTH 1024
#define TEXHEIGHT 512

/*
** フレームバッファオブジェクト
*/
#define FBOWIDTH 512
#define FBOHEIGHT 512

/*
** 視点の位置
*/
#define DISTANCE 3.0f

/*
** 深度の範囲
*/
#define ZNEAR 0.1f
#define ZFAR 10.0f

/*
** 回転の周期（秒）
*/
#define CYCLE 10.0

/*
** シェーダ
*/
#include "GgSimpleShader.h"
class DisplaceShader
  : public GgSimpleShader
{
  // 変位マップのミューテックスオブジェクト
  HANDLE hMutex;

  // 変位マップのテクスチャ
  const GLfloat *depth;

  // 変位マップのテクスチャ名
  GLuint dmap;

  // 変位マップのサンプラの uniform 変数の場所
  GLint dmapLoc;

  // テクスチャ座標のスケール
  GLfloat scale[2];

  // テクスチャ座標のスケールの uniform 変数の場所
  GLint scaleLoc;

  // テクスチャ座標の間隔
  GLfloat psize[2];

  // テクスチャ座標の間隔の uniform 変数の場所
  GLint psizeLoc;

  // 画素の実空間における間隔
  GLfloat pitch[2];

  // 画素の実空間における間隔の uniform 変数の場所
  GLint pitchLoc;

public:

  // デストラクタ
  virtual ~DisplaceShader(void)
  {
    CloseHandle(hMutex);
  }

  // コンストラクタ
  DisplaceShader(
    const char *vert = "displace.vert",
    const char *frag = "displace.frag",
    const char *geom = 0,
    GLint nvarying = 0,
    const char **varyings = 0
    )
    : GgSimpleShader(vert, frag, geom, nvarying, varyings)
  {
    // プログラム名
    GLuint program = get();

    // 変位マップのサンプラの unniform 変数の場所を得る
    dmapLoc = glGetUniformLocation(program, "dmap");

    // テクスチャ座標のスケールの uniform 変数の場所を得る
    scaleLoc = glGetUniformLocation(program, "scale");

    // テクスチャ座標の間隔の uniform 変数の場所を得る
    psizeLoc = glGetUniformLocation(program, "psize");

    // 画素の実空間における間隔の uniform 変数の場所を得る
    pitchLoc = glGetUniformLocation(program, "pitch");

    // 変位マップのミューテックスオブジェクトを作成する
    hMutex = CreateMutex(NULL, FALSE, strMutexName);

    // 変位マップのテクスチャメモリを準備する
    depth = 0;
    glGenTextures(1, &dmap);
    glBindTexture(GL_TEXTURE_2D, dmap);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, TEXWIDTH, TEXHEIGHT, 0, GL_RED, GL_FLOAT, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);

    // テクスチャ座標のスケールを求める
    scale[0] = (GLfloat)MESHSLICES / (GLfloat)TEXWIDTH;
    scale[1] = (GLfloat)MESHSTACKS / (GLfloat)TEXHEIGHT;

    // テクスチャ座標の間隔を求める
    psize[0] = 1.0f / (GLfloat)TEXWIDTH;
    psize[1] = 1.0f / (GLfloat)TEXHEIGHT;

    // 画素の実空間における間隔を求める
    pitch[0] = MESHWIDTH / (GLfloat)MESHSLICES;
    pitch[1] = MESHHEIGHT / (GLfloat)MESHSTACKS;
  }
  DisplaceShader(const DisplaceShader &o)
    : GgSimpleShader(o), hMutex(o.hMutex), dmap(o.dmap), dmapLoc(o.dmapLoc), psizeLoc(o.psizeLoc), pitchLoc(o.pitchLoc)
  {
    scale[0] = o.scale[0];
    scale[1] = o.scale[1];

    psize[0] = o.psize[0];
    psize[1] = o.psize[1];

    pitch[0] = o.pitch[0];
    pitch[1] = o.pitch[1];
  }

  // 代入
  DisplaceShader &operator=(const DisplaceShader &o)
  {
    if (&o != this)
    {
      DisplaceShader::operator=(o);

      hMutex = o.hMutex;

      dmap = o.dmap;
      dmapLoc = o.dmapLoc;

      scale[0] = o.scale[0];
      scale[1] = o.scale[1];
      scaleLoc = o.scaleLoc;

      psize[0] = o.psize[0];
      psize[1] = o.psize[1];
      psizeLoc = o.psizeLoc;

      pitch[0] = o.pitch[0];
      pitch[1] = o.pitch[1];
      pitchLoc = o.pitchLoc;
    }
    return *this;
  }

  // 使用する変位マップ
  void setDepth(const GLfloat *depth)
  {
    this->depth = depth;
  }

  // シェーダの使用開始
  virtual void use(GLuint vert, ...) const
  {
    va_list list;
    va_start(list, vert);
    const GLuint norm = va_arg(list, GLuint);
    va_end(list);

    // 基底クラスのシェーダの設定を呼び出す
    GgSimpleShader::use(vert, norm);

    // テクスチャユニットを指定する
    glActiveTexture(GL_TEXTURE0);

    // uniform 変数を設定する
    glUniform1i(dmapLoc, 0);
    glUniform2fv(scaleLoc, 1, scale);
    glUniform2fv(psizeLoc, 1, psize);
    glUniform2fv(pitchLoc, 1, pitch);

    // 変位テクスチャを有効にする
    glBindTexture(GL_TEXTURE_2D, dmap);

    // ミューテックスオブジェクトを獲得する
    if (WaitForSingleObject(hMutex, 0) != WAIT_TIMEOUT)
    {
      // テクスチャメモリに変位テクスチャを転送する
      glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, MESHSLICES, MESHSTACKS, GL_RED, GL_FLOAT, depth);

      // ミューテックスオブジェクトを解放する
      ReleaseMutex(hMutex);
    }
  }

  // シェーダの使用終了
  virtual void unuse(void) const
  {
    // 変位テクスチャを無効にする
    glBindTexture(GL_TEXTURE_2D, 0);

    // 基底クラスのシェーダの設定を呼び出す
    GgSimpleShader::unuse();
  }
};

/*
** 後始末
*/
static void leave(void)
{
  delete mesh->getShader();
  delete mesh;

  UnmapViewOfFile(depth);
  CloseHandle(hShare);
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

  // メッシュを構成する頂点のパラメータ座標の算出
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
  delete[] vert;
  delete[] norm;
  delete[] face;

  // シェーダプログラムの読み込み
  DisplaceShader *displace = new DisplaceShader();

  // 光源
  displace->setLightPosition(3.0f, 4.0f, 5.0f);
  displace->setLightAmbient(0.2f, 0.2f, 0.2f);
  displace->setLightDiffuse(1.0f, 1.0f, 1.0f);
  displace->setLightSpecular(1.0f, 1.0f, 1.0f);

  // 材質
  displace->setMaterialAmbient(0.7f, 0.7f, 0.7f);
  displace->setMaterialDiffuse(0.7f, 0.7f, 0.7f);
  displace->setMaterialSpecular(0.3f, 0.3f, 0.3f);
  displace->setMaterialShininess(60.0f);

  // メッシュデータにシェーダを結合する
  mesh->attachShader(displace);

  // 初期設定
  glClearColor(0.3f, 0.5f, 0.8f, 0.0f);
  glDisable(GL_CULL_FACE);
  glEnable(GL_DEPTH_TEST);

  // 後始末の予約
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
  mp.loadPerspective(0.6f, (GLfloat)w / (GLfloat)h, ZNEAR, ZFAR);

  // トラックボールする範囲
  tb.region(w, h);

#if FBO
  // フレームバッファオブジェクトを使うときはウィンドウサイズを保存しておく
  winW = w;
  winH = h;
#endif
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
    return EXIT_FAILURE;
  }

  // OpenGL Version 3.1 を指定する
  glfwOpenWindowHint(GLFW_OPENGL_VERSION_MAJOR, 3);
  glfwOpenWindowHint(GLFW_OPENGL_VERSION_MINOR, 1);

  // GLFW のウィンドウを開く
#if STEREO
  GLFWvidmode m;
  glfwGetDesktopMode(&m);
  GLfloat screenw = (GLfloat)m.Width * WINDOWSCALE;
  GLfloat screenh = (GLfloat)m.Height * WINDOWSCALE;
  if (!glfwOpenWindow(m.Width, m.Height, m.RedBits, m.GreenBits, m.BlueBits, 8, 24, 8, GLFW_FULLSCREEN))
#else
  if (!glfwOpenWindow(0, 0, 8, 8, 8, 8, 24, 8, GLFW_WINDOW))
#endif
  {
    // ウィンドウが開けなかった
    std::cerr << "Can't open GLFW window." << std::endl;
    return EXIT_FAILURE;
  }

  // 開いたウィンドウに対する設定
  glfwSwapInterval(1);
  glfwSetWindowTitle("4D Sensor Sample");
  glfwSetWindowSizeCallback(resize);

  // 補助プログラムの初期化
  ggInit();

  // OpenGL の初期設定
  init();

#if STEREO
  // マウスカーソルを表示する
  glfwEnable(GLFW_MOUSE_CURSOR);

  // 立体視（インターレース方式）のマスクを作る
  int emask[32];   // 偶数番目のライン用マスク
  int omask[32];   // 奇数番目のライン用マスク
  for (int i = 0; i < 32; ++i)
    emask[i] = ~(omask[i] = -(i & 1));

  // 描画するポリゴンにマスクをかける
  glEnable(GL_POLYGON_STIPPLE);
#endif

#if FBO
  // フレームバッファオブジェクト用のカラーテクスチャ
  GLuint ctex;
  glGenTextures(1, &ctex);
  glBindTexture(GL_TEXTURE_2D, ctex);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, FBOWIDTH, FBOHEIGHT, 0, GL_RGBA, GL_UNSIGNED_BYTE, 0);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glBindTexture(GL_TEXTURE_2D, 0);

  // フレームバッファオブジェクト用のデプステクスチャ
  GLuint dtex;
  glGenTextures(1, &dtex);
  glBindTexture(GL_TEXTURE_2D, dtex);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT, FBOWIDTH, FBOHEIGHT, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_BYTE, 0);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glBindTexture(GL_TEXTURE_2D, 0);

  // フレームバッファオブジェクト
  GLuint fbo;
  glGenFramebuffers(1, &fbo);
  glBindFramebuffer(GL_FRAMEBUFFER, fbo);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, ctex, 0);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, dtex, 0);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
#endif

  // 視野変換行列
  GgMatrix mv;
  mv.loadTranslate(0.0f, 0.0f, -DISTANCE);

  // シェーダ
  DisplaceShader *displace = dynamic_cast<DisplaceShader *>(mesh->getShader());

  // 共有メモリ
  hShare = CreateFileMapping(INVALID_HANDLE_VALUE, NULL, PAGE_READONLY, 0, MEMSIZE, strShareName);
  if(hShare == INVALID_HANDLE_VALUE)
  {
    std::cerr << "Can't get shared memory." << std::endl;
    return EXIT_FAILURE;
  }
  depth = (GLfloat *)MapViewOfFile(hShare, FILE_MAP_READ, 0, 0, MEMSIZE);
  displace->setDepth(depth);

  // マウスボタンの状態のリセット
  bool mouse_l = false;
  bool mouse_r = false;

  // ドラッグ位置のリセット
  GLfloat x = 0.0f;
  GLfloat y = 0.0f;

  // マウスホイールの値のリセット
  glfwSetMouseWheel(0);

  // マウスの現在位置を取得する
  int x0, y0;
  glfwGetMousePos(&x0, &y0);

  // 図形を表示する
  while (glfwGetWindowParam(GLFW_OPENED) != GL_FALSE && glfwGetKey(GLFW_KEY_ESC) == GLFW_RELEASE)
  {
    // マウスの現在位置を取得する
    int x1, y1;
    glfwGetMousePos(&x1, &y1);

    // マウスホイールの値
    GLfloat z = (GLfloat)glfwGetMouseWheel() * 0.01f;

    // ウィンドウのサイズ
    int w, h;
    glfwGetWindowSize(&w, &h);

    // 左マウスボタン操作
    if (glfwGetMouseButton(GLFW_MOUSE_BUTTON_LEFT) != GLFW_RELEASE)
    {
      if (mouse_l)
      {
        // 左ボタンドラッグ
        if (z > -ZFAR)
        {
          // ウィンドウのサイズを取得する
          int w, h;
          glfwGetWindowSize(&w, &h);

          // マウスの移動量からオブジェクトの平行移動量を求める
          x += 2.0f * ZFAR * (GLfloat)(x1 - x0) / ((GLfloat)w * (z + ZFAR));
          y -= 2.0f * ZFAR * (GLfloat)(y1 - y0) / ((GLfloat)h * (z + ZFAR));
        }
        // 現在のマウス位置を保存しておく
        x0 = x1;
        y0 = y1;
      }
      else
      {
        // 左ボタン押下
        glfwGetMousePos(&x0, &y0);
        mouse_l = true;
      }
    }
    else
    {
      mouse_l = false;
    }

    // 変換行列に平行移動量を設定
    GgMatrix mt;
    mt.loadTranslate(x / (z + 1.0f), y * (z + 1.0f), z);

    // マウスの現フレームでの位置を保存
    x0 = x1;
    y0 = y1;

    // 右マウスボタン操作
    if (glfwGetMouseButton(GLFW_MOUSE_BUTTON_RIGHT) != GLFW_RELEASE)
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

#if STEREO
    // 上矢印キー操作
    if (glfwGetKey(GLFW_KEY_UP) != GLFW_RELEASE)
    {
      parallax += PARALLAXSTEP;
    }

    // 下矢印キー操作
    if (glfwGetKey(GLFW_KEY_DOWN) != GLFW_RELEASE)
    {
      parallax -= PARALLAXSTEP;
    }
#endif

    // 現在時刻を回転角に換算
    double t = glfwGetTime();
    t /= CYCLE;
    t -= floor(t);

    // スケーリングと回転
    GgMatrix ms;
    ms.loadRotateZ((GLfloat)t * 6.283185f);
    ms.scale(MESHWIDTH, MESHHEIGHT, 1.0f);
    ms.translate(-0.5f, -0.5f, 0.0f);

#if FBO
    // フレームバッファオブジェクトへの描画開始
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, FBOWIDTH, FBOHEIGHT);
#endif

    // 画面クリア
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

#if STEREO
    // スクリーンのオフセット量
    GLfloat offset = ZNEAR * parallax * z / DISTANCE;
    // 左目は偶数番目の走査線だけに描画する
    glPolygonStipple((GLubyte *)emask);
    mp.loadFrustum(-screenw - offset, screenw + offset, -screenh, screenh, ZNEAR, ZFAR);
    mt.translate(-parallax, 0.0f, 0.0f);
    displace->loadMatrix(mp, mv * mt * tb.get() * ms);
    mesh->draw();
    // 右目は奇数番目の走査線だけに描画する
    glPolygonStipple((GLubyte *)omask);
    mp.loadFrustum(-screenw + offset, screenw - offset, -screenh, screenh, ZNEAR, ZFAR);
    mt.translate( parallax, 0.0f, 0.0f);
    displace->loadMatrix(mp, mv * mt * tb.get() * ms);
    mesh->draw();
#else
    // カラーバッファへのレンダリング
    displace->loadMatrix(mp, mv * mt * tb.get() * ms);
    mesh->draw();
#endif

#if FBO
    // フレームバッファオブジェクトへの描画終了
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, winW, winH);
#endif

    // ダブルバッファリング
    glfwSwapBuffers();
  }

  return EXIT_SUCCESS;
}
