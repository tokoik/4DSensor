#version 140

// 反射光強度
in vec4 iamb;   // 環境光の反射光
in vec4 idiff;  // 拡散反射光
in vec4 ispec;  // 鏡面反射光

// 画素色
out vec4 fc;

void main(void)
{
  // 色バッファへの書き込み
  fc = iamb + idiff + ispec;
}
