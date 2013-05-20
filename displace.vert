#version 140

// 高さマップ
uniform sampler2D hmap;

// テクスチャ座標のスケール
uniform vec2 scale;

// テクスチャ座標の間隔
uniform vec2 psize;

// 画素の実空間における間隔
uniform vec2 pitch;

// 光源
uniform vec4 lpos;  // 位置
uniform vec4 lamb;  // 環境光成分
uniform vec4 ldiff; // 拡散反射光成分
uniform vec4 lspec; // 鏡面反射光成分

// 材質
uniform vec4 kamb;  // 環境光の反射係数
uniform vec4 kdiff; // 拡散反射係数
uniform vec4 kspec; // 鏡面反射係数
uniform float kshi; // 輝き係数

// 変換行列
uniform mat4 mw;    // 視点座標系への変換行列
uniform mat4 mc;    // クリッピング座標系への変換行列
uniform mat4 mg;    // 法線ベクトルの変換行列

// 頂点属性
in vec4 pv;         // ローカル座標系の頂点位置
in vec4 nv;         // 頂点の法線ベクトル

// 反射光強度
out vec4 iamb;      // 環境光の反射光
out vec4 idiff;     // 拡散反射光
out vec4 ispec;     // 鏡面反射光

void main(void)
{
  // テクスチャ座標
  vec2 t = pv.xy * scale;

  // 高さ
  float z = texture2D(hmap, t).r;

  // 法線
  vec3 vx = vec3(pitch.x, 0.0, texture2D(hmap, t + vec2(psize.x, 0.0f)).r - z);
  vec3 vy = vec3(0.0, pitch.y, texture2D(hmap, t + vec2(0.0f, psize.y)).r - z);

  // 陰影計算の準備
  vec4 q = vec4(pv.xy, pv.z + z, pv.w);
  vec4 p = mw * q;
  vec3 v = normalize(p.xyz / p.w);
  vec3 l = normalize((lpos * p.w - p * lpos.w).xyz);
  vec3 n = normalize((mg * vec4(cross(vx, vy), 0.0)).xyz);
  vec3 h = normalize(l - v);

  // 疑似カラー (z を [0, 6] の範囲に変換)
  z *= 30.0;
  vec4 c = vec4(
    clamp(abs(z - 3.0) - 1.0, 0.0, 1.0),
	clamp(2.0 - abs(z - 2.0), 0.0, 1.0),
	clamp(2.0 - abs(z - 4.0), 0.0, 1.0),
	1.0);

  // 陰影計算
  idiff = max(dot(n, l), 0.0) * c * kdiff * ldiff;
  ispec = pow(max(dot(n, h), 0.0), kshi) * kspec * lspec;
  iamb = kamb * lamb;

  // 頂点位置の算出
  gl_Position = mc * q;
}
