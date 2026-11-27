#define _USE_MATH_DEFINES
#define DIRECTINPUT_VERSION 0x0800
#include "DebugCamera.h"
#include "MyMath.h"
#include "Input.h"
#include "WinApp.h"
#include "DirectXCommon.h"
#include "Logger.h"
#include "StringUtility.h"
#include "D3DResourceLeakChecker.h"

#include <windows.h>
#include <cstdint>
#include <string>
#include <cmath>
#include <vector>
#include <list>
#include <filesystem>
#include <fstream>
#include <chrono>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <dxgidebug.h>
#include <cassert>
#include <format>
#include <dxcapi.h>
#include <fstream>
#include <sstream>
#include <wrl.h>
#include <random>
#include <xaudio2.h>
#include <dinput.h>
#include <numbers>


#ifdef USE_IMGUI
#include "imgui.h"
#include "imgui_impl_dx12.h"
#include "imgui_impl_win32.h"
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hwnd, UINT msg, WPARAM wPram, LPARAM lPram);
#endif

#pragma comment(lib,"dxcompiler.lib")
#pragma comment(lib,"dxguid.lib")
#pragma comment(lib,"d3d12.lib")
#pragma comment(lib,"dxgi.lib")
#pragma comment(lib,"xaudio2.lib")
#pragma comment(lib,"dinput8.lib")
#pragma comment(lib,"dxguid.lib")

#include <assimp\Importer.hpp>
#include <assimp\scene.h>
#include <assimp\postprocess.h>

enum BlendMode {
	kBlendModeNone,//ブレンドなし
	kBlendModeNomral,//通常ブレンドα
	kBlendModeAdd,//加算ブレンド
	kBlendModeSubtract,//減算ブレンド
	kBlendModeMultiply,//乗算ブレンド
	kBlendModeScreen,//スクリーンブレンド
	kCount0fBlendMode,//利用なし
};

enum SpecularType {
	kSpecularTypePhong,//フォン反射
	kSpecularTypeBlinnPhong,//ブリンフォン反射
	kCountOfSpecularType,
};

struct VertexData {
	Vector4 position;
	Vector2 texcoord;
	Vector3 normal;
};

struct Material {
	Vector4 color;
	int32_t enableLighting;
	int32_t specularType;//0:Phong 1:BlinnPhong
	float shininess;//光沢度
	float padding;
	Matrix4x4 uvTransform;
};
struct ParticleForrGPU {
	Matrix4x4 WVP;
	Matrix4x4 world;
	Vector4 color;
};

struct TransformationMatrix {
	Matrix4x4 WVP;
	Matrix4x4 World;
	Matrix4x4 WorldInverseTranspose;
};

struct DirectionalLight {
	Vector4 color;
	Vector3 direction;
	float intensity;
};

struct PointLight {
	Vector4 color;
	Vector3 position;
	float intensity;
};

struct MaterialData {
	std::string textureFilePath;
};

struct ModelData {
	std::vector<VertexData>vertices;
	MaterialData material;
};

struct ChunkHeader {
	char id[4];
	int32_t size;
};

struct RiffHeader {
	ChunkHeader chunk;
	char type[4];
};

struct FormatChunk {
	ChunkHeader chunk;
	WAVEFORMATEX fmt;
};

struct SoundData {
	//波系フォーマット
	WAVEFORMATEX wfex;
	//バッファの先頭アドレス
	BYTE* pBuffer;
	//バッファのサイズ
	unsigned int bufferSize;
};

struct Particle {
	Transform transform;
	Vector3 velocity;
	Vector4 color;
	float lifeTime;
	float currentTime;
	bool isFire = false;
	int blast = 0;
};

struct Emitter {
	Transform transform;//エミッタのTransform
	uint32_t count;//発生数
	float frequency;//発生頻度
	float frequencyTime;//頻度用時刻
};

struct AABB {
	Vector3 min;
	Vector3 max;
};

struct AccelerationField {
	Vector3 acceleration;
	AABB area;
};

struct CameraForGPU {
	Vector3 worldPosition;
};

struct SpotLight {
	Vector4 color;
	Vector3 position;
	float intensity;
	Vector3 direction;
	float distance;
	float decay;
	float cosAngle;
	float padding[2];
};

bool IsCollision(const AABB& aabb, const Vector3& point) {
	return (aabb.min.x <= point.x && point.x <= aabb.max.x) &&
		(aabb.min.y <= point.y && point.y <= aabb.max.y) &&
		(aabb.min.z <= point.z && point.z <= aabb.max.z);
}

Matrix4x4 Transpose(const Matrix4x4& m) {
	Matrix4x4 r;
	for (int i = 0; i < 4; ++i)
		for (int j = 0; j < 4; ++j)
			r.m[i][j] = m.m[j][i];
	return r;
}

Matrix4x4 MakeIdentity4x4() {
	Matrix4x4 result;
	result.m[0][0] = 1.0f; result.m[0][1] = 0.0f; result.m[0][2] = 0.0f; result.m[0][3] = 0.0f;
	result.m[1][0] = 0.0f; result.m[1][1] = 1.0f; result.m[1][2] = 0.0f; result.m[1][3] = 0.0f;
	result.m[2][0] = 0.0f; result.m[2][1] = 0.0f; result.m[2][2] = 1.0f; result.m[2][3] = 0.0f;
	result.m[3][0] = 0.0f; result.m[3][1] = 0.0f; result.m[3][2] = 0.0f; result.m[3][3] = 1.0f;
	return result;
}

// 行列の掛け算 (A × B)
Matrix4x4 Multiply(const Matrix4x4& m1, const Matrix4x4& m2) {
	Matrix4x4 result{};
	for (int row = 0; row < 4; ++row) {
		for (int col = 0; col < 4; ++col) {
			result.m[row][col] =
				m1.m[row][0] * m2.m[0][col] +
				m1.m[row][1] * m2.m[1][col] +
				m1.m[row][2] * m2.m[2][col] +
				m1.m[row][3] * m2.m[3][col];
		}
	}
	return result;
}

Matrix4x4 MakeTranslationMatrix(const Vector3& translate) {
	Matrix4x4 matrix = {};
	matrix.m[0][0] = 1.0f;
	matrix.m[1][1] = 1.0f;
	matrix.m[2][2] = 1.0f;
	matrix.m[3][3] = 1.0f;
	matrix.m[3][0] = translate.x;
	matrix.m[3][1] = translate.y;
	matrix.m[3][2] = translate.z;
	return matrix;
}

Matrix4x4 MakeScaleMatrix(const Vector3& scale) {
	Matrix4x4 matrix = {};
	matrix.m[0][0] = scale.x;
	matrix.m[1][1] = scale.y;
	matrix.m[2][2] = scale.z;
	matrix.m[3][3] = 1.0f;
	return matrix;
}

Matrix4x4 MakeRotateXMatrix(float radian) {
	Matrix4x4 matrix = {};
	float c = cosf(radian);
	float s = sinf(radian);
	matrix.m[0][0] = 1.0f;
	matrix.m[0][1] = 0.0f;
	matrix.m[0][2] = 0.0f;
	matrix.m[1][0] = 0.0f;
	matrix.m[1][1] = c;
	matrix.m[1][2] = s;
	matrix.m[2][0] = 0.0f;
	matrix.m[2][1] = -s;
	matrix.m[2][2] = c;
	matrix.m[3][0] = 0.0f;
	matrix.m[3][1] = 0.0f;
	matrix.m[3][2] = 0.0f;
	matrix.m[3][3] = 1.0f;

	return matrix;
}

Matrix4x4 MakeRotateYMatrix(float radian) {
	Matrix4x4 matrix = {};
	float c = cosf(radian);
	float s = sinf(radian);
	matrix.m[0][0] = c;
	matrix.m[0][1] = 0.0f;
	matrix.m[0][2] = -s;
	matrix.m[1][0] = 0.0f;
	matrix.m[1][1] = 1.0f;
	matrix.m[1][2] = 0.0f;
	matrix.m[2][0] = s;
	matrix.m[2][1] = 0.0f;
	matrix.m[2][2] = c;
	matrix.m[3][0] = 0.0f;
	matrix.m[3][1] = 0.0f;
	matrix.m[3][2] = 0.0f;
	matrix.m[3][3] = 1.0f;
	return matrix;
}

Matrix4x4 MakeRotateZMatrix(float radian) {
	Matrix4x4 matrix = {};
	float c = cosf(radian);
	float s = sinf(radian);
	matrix.m[0][0] = c;
	matrix.m[0][1] = -s;
	matrix.m[0][2] = 0.0f;
	matrix.m[1][0] = s;
	matrix.m[1][1] = c;
	matrix.m[1][2] = 0.0f;
	matrix.m[2][0] = 0.0f;
	matrix.m[2][1] = 0.0f;
	matrix.m[2][2] = 1.0f;
	matrix.m[3][0] = 0.0f;
	matrix.m[3][1] = 0.0f;
	matrix.m[3][2] = 0.0f;
	matrix.m[3][3] = 1.0f;
	return matrix;
}

// アフィン変換行列の作成 (S × R × T)
Matrix4x4 MakeAffineMatrix(const Vector3& scale, const Vector3& rotate, const Vector3& translate) {
	//// 1. スケーリング行列 (S)
	//Matrix4x4 matScale = MakeIdentity4x4();
	//matScale.m[0][0] = scale.x;
	//matScale.m[1][1] = scale.y;
	//matScale.m[2][2] = scale.z;

	//// 2. 回転行列 (R) - X, Y, Z軸の回転を合成 (XYZの順)
	//float sx = std::sin(rotate.x), cx = std::cos(rotate.x);
	//float sy = std::sin(rotate.y), cy = std::cos(rotate.y);
	//float sz = std::sin(rotate.z), cz = std::cos(rotate.z);

	//Matrix4x4 matRotX = MakeIdentity4x4();
	//matRotX.m[1][1] = cx;  matRotX.m[1][2] = sx;
	//matRotX.m[2][1] = -sx; matRotX.m[2][2] = cx;

	//Matrix4x4 matRotY = MakeIdentity4x4();
	//matRotY.m[0][0] = cy; matRotY.m[0][2] = -sy;
	//matRotY.m[2][0] = sy; matRotY.m[2][2] = cy;

	//Matrix4x4 matRotZ = MakeIdentity4x4();
	//matRotZ.m[0][0] = cz;  matRotZ.m[0][1] = sz;
	//matRotZ.m[1][0] = -sz; matRotZ.m[1][1] = cz;

	//// 回転を合成 (R = X × Y × Z)
	//Matrix4x4 matRot = Multiply(Multiply(matRotX, matRotY), matRotZ);

	//// 3. 平行移動行列 (T)
	//Matrix4x4 matTranslate = MakeIdentity4x4();
	//matTranslate.m[3][0] = translate.x;
	//matTranslate.m[3][1] = translate.y;
	//matTranslate.m[3][2] = translate.z;

	//// 4. 全部を合成 (世界変換行列 = S × R × T)
	//// ※DirectXの行ベクトル方式(Row-Major)に合わせた掛け算順序です
	//Matrix4x4 matScaleRot = Multiply(matScale, matRot);
	//Matrix4x4 result = Multiply(matScaleRot, matTranslate);

	//return result;

	Matrix4x4 rotMad = Multiply(Multiply(MakeRotateXMatrix(rotate.x), MakeRotateYMatrix(rotate.y)), MakeRotateZMatrix(rotate.z));
	return Multiply(Multiply(MakeScaleMatrix(scale), rotMad), MakeTranslationMatrix(translate));
}

Matrix4x4 MakePerspectiveFovMatrix(float fovY, float aspect, float nearClip, float farClip) {
	// ゼロ除算の防止
	assert(aspect != 0.0f);
	assert(farClip != nearClip);

	float scaleY = 1.0f / std::tan(fovY / 2.0f);
	float scaleX = scaleY / aspect;
	float rangeInv = 1.0f / (farClip - nearClip);

	Matrix4x4 result = {};

	result.m[0][0] = scaleX;
	result.m[1][1] = scaleY;
	result.m[2][2] = farClip * rangeInv;          // ★ 左手系用の符号に変更
	result.m[2][3] = 1.0f;                        // ★ 左手系では前方が +Z 方向のため 1.0f に変更
	result.m[3][2] = -nearClip * farClip * rangeInv; // ★ 左手系用の符号に変更

	// 残りの成分は 0 固定（初期化時の `{}` で 0 になっています）
	return result;
}

Matrix4x4 MakeOrthographicMatrix(float left, float top, float right, float bottom, float nearClip, float farClip) {
	// ゼロ除算の防止
	assert(right != left);
	assert(top != bottom);
	assert(farClip != nearClip);

	Matrix4x4 result = {};

	// スケーリング成分
	result.m[0][0] = 2.0f / (right - left);
	result.m[1][1] = 2.0f / (top - bottom);
	result.m[2][2] = 1.0f / (farClip - nearClip); // ★左手系・深度0〜1用

	// 平行移動成分（4行目: main.cppの行列の掛け算順序に準拠）
	result.m[3][0] = (left + right) / (left - right);
	result.m[3][1] = (top + bottom) / (bottom - top);
	result.m[3][2] = nearClip / (nearClip - farClip); // ★左手系・深度0〜1用
	result.m[3][3] = 1.0f;

	return result;
}

Matrix4x4 Inverse(const Matrix4x4& mat) {
	Matrix4x4 result = {};
	float inv[16], det;
	float m[16];

	// 一次元配列に展開して計算しやすくする
	for (int i = 0; i < 4; ++i) {
		for (int j = 0; j < 4; ++j) {
			m[i * 4 + j] = mat.m[i][j];
		}
	}

	// 余因子行列の計算
	inv[0] = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] + m[9] * m[7] * m[14] + m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
	inv[4] = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] - m[8] * m[7] * m[14] - m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
	inv[8] = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] + m[8] * m[7] * m[13] + m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
	inv[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] - m[8] * m[6] * m[13] - m[12] * m[5] * m[10] + m[12] * m[6] * m[9];

	inv[1] = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] - m[9] * m[3] * m[14] - m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
	inv[5] = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] + m[8] * m[3] * m[14] + m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
	inv[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] - m[8] * m[3] * m[13] - m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
	inv[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] + m[8] * m[2] * m[13] + m[12] * m[1] * m[10] - m[12] * m[2] * m[9];

	inv[2] = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] - m[5] * m[2] * m[15] + m[5] * m[3] * m[14] + m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
	inv[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] - m[4] * m[3] * m[14] - m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
	inv[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] + m[4] * m[3] * m[13] + m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
	inv[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] - m[4] * m[2] * m[13] - m[12] * m[1] * m[6] + m[12] * m[2] * m[5];

	inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] - m[5] * m[3] * m[10] - m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
	inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] + m[4] * m[3] * m[10] + m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
	inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] - m[4] * m[3] * m[9] - m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
	inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] + m[4] * m[2] * m[9] + m[8] * m[1] * m[6] - m[8] * m[2] * m[5];

	// 行列式（Determinant）の計算
	det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];

	// 行列式が0（逆行列が存在しない）場合はアサーションを出すか、単位行列などを返す
	if (det == 0.0f) {
		assert(false && "Matrix is singular and cannot be inverted.");
		return result; // ゼロ初期化された行列
	}

	det = 1.0f / det;

	// 結果を二次元配列に戻す
	for (int i = 0; i < 4; ++i) {
		for (int j = 0; j < 4; ++j) {
			result.m[i][j] = inv[i * 4 + j] * det;
		}
	}

	return result;
}

Transform uvTransformSprite{
	{ 1.0f,1.0f,1.0f },
	{ 0.0f,0.0f,0.0f },
	{ 0.0f,0.0f,0.0f },
};

Particle MakeNewParticle(std::mt19937& randomEngine, const Vector3& translate) {
	std::uniform_real_distribution<float> distribution(-1.0f, 1.0f);
	Particle particle;
	particle.transform.scale = { 0.3f,0.3f,0.3f };
	particle.transform.rotate = { 0.0f,0.0f,0.0f };
	particle.transform.translate = { distribution(randomEngine),distribution(randomEngine),distribution(randomEngine) };
	particle.velocity = { distribution(randomEngine), distribution(randomEngine), distribution(randomEngine) };

	Vector3 randomTranslate{ distribution(randomEngine),distribution(randomEngine),distribution(randomEngine) };
	particle.transform.translate.x = translate.x + randomTranslate.x;
	particle.transform.translate.y = translate.y + randomTranslate.y;
	particle.transform.translate.z = translate.z + randomTranslate.z;

	std::uniform_real_distribution<float>distTime(1.0f, 3.0f);
	particle.lifeTime = distTime(randomEngine);
	particle.currentTime = 0;

	std::uniform_real_distribution<float> distColor(0.0f, 1.0f);
	particle.color = { distColor(randomEngine),distColor(randomEngine), distColor(randomEngine), 1.0f };
	return particle;
}

Vector4 FireColor(float t) {
	Vector4 c;
	if (t < 0.3f) {
		float k = t / 0.3f;
		c = { 1.0f,1.0f - 0.5f * k,0.6f - 0.5f * k,1.0f };
	}
	else {
		float k = (t - 0.3f) / 0.7f;
		c = { 1.0f - 0.7f * k,0.5f - 0.5f * k,0.1f - 0.1f * k,1.0f };
	}
	return c;
}

Particle MakeFireParticle(std::mt19937& rng, const Vector3& center, float radius) {
	std::uniform_real_distribution<float> dist01(0.0f, 1.0f);
	std::uniform_real_distribution<float> distSigned(-1.0f, 1.0f);

	float angle = dist01(rng) * 6.2831853f;
	float r = radius * std::sqrt(dist01(rng));

	Particle p;
	p.transform.scale = { 0.4f, 0.4f, 0.4f };
	p.transform.rotate = { 0.0f, 0.0f, 0.0f };
	p.transform.translate = { center.x + std::cos(angle) * r, center.y, center.z + std::sin(angle) * r };
	p.velocity = { distSigned(rng) * 0.3f, 1.5f + dist01(rng) * 1.5f, distSigned(rng) * 0.3f };  // 上向き+ゆらぎ
	p.lifeTime = 0.8f + dist01(rng) * 0.8f;
	p.currentTime = 0.0f;
	p.color = { 1.0f, 1.0f, 1.0f, 1.0f };
	p.isFire = true;
	return p;
}

// ---------------- 爆発 ----------------
enum BlastKind { kBlastNone, kBlastBall, kBlastSpark, kBlastRing, kBlastFlash };

float Lerp1(float a, float b, float k) { return a + (b - a) * k; }

// 白黄 → オレンジ → 暗い赤
Vector4 ExplosionColor(float t) {
	if (t < 0.15f) {
		float k = t / 0.15f;
		return { 1.0f, Lerp1(1.0f, 0.8f, k), Lerp1(0.8f, 0.3f, k), 1.0f };
	}
	else if (t < 0.5f) {
		float k = (t - 0.15f) / 0.35f;
		return { 1.0f, Lerp1(0.8f, 0.4f, k), Lerp1(0.3f, 0.05f, k), 1.0f };
	}
	float k = (t - 0.5f) / 0.5f;
	return { Lerp1(1.0f, 0.4f, k), Lerp1(0.4f, 0.1f, k), Lerp1(0.05f, 0.02f, k), 1.0f };
}

// 爆発パーティクルの速度更新(減速・重力)
void UpdateBlastVelocity(Particle& p, float dt) {
	switch (p.blast) {
	case kBlastBall: {
		float drag = (std::max)(0.0f, 1.0f - 3.0f * dt);
		p.velocity.x *= drag; p.velocity.y *= drag; p.velocity.z *= drag;
		break;
	}
	case kBlastRing: {
		float drag = (std::max)(0.0f, 1.0f - 2.0f * dt);
		p.velocity.x *= drag; p.velocity.z *= drag;
		break;
	}
	case kBlastSpark:
		p.velocity.y -= 9.8f * dt;
		break;
	default:
		break;
	}
}

// 爆発パーティクルの見た目(大きさ・色・透明度)
void ApplyBlastLook(const Particle& p, float t, Vector3& drawScale, Vector4& color, float& alpha) {
	float s = 1.0f;
	switch (p.blast) {
	case kBlastBall:
		s = 1.0f + 0.8f * t;
		color = ExplosionColor(t);
		break;
	case kBlastSpark:
		s = 1.0f - 0.7f * t;
		color = { 1.0f, 0.9f - 0.5f * t, 0.5f - 0.4f * t, 1.0f };
		break;
	case kBlastRing:
		s = 1.0f + 0.5f * t;
		color = { 1.0f, 0.8f, 0.5f, 1.0f };
		break;
	case kBlastFlash:
		s = 1.0f + 0.5f * t;
		color = { 1.0f, 1.0f, 1.0f, 1.0f };
		alpha = alpha * alpha;   // 急に消える
		break;
	default:
		break;
	}
	drawScale = { drawScale.x * s, drawScale.y * s, drawScale.z * s };
}

// 爆発の生成
void MakeExplosion(std::mt19937& rng, const Vector3& center, std::list<Particle>& out) {
	std::uniform_real_distribution<float> d01(0.0f, 1.0f);
	std::uniform_real_distribution<float> dSigned(-1.0f, 1.0f);
	const float kTwoPi = 6.2831853f;

	auto randomDir = [&]() {
		float z = dSigned(rng);
		float phi = d01(rng) * kTwoPi;
		float r = std::sqrt(1.0f - z * z);
		return Vector3{ r * std::cos(phi), z, r * std::sin(phi) };
		};

	auto make = [&](int kind, const Vector3& vel, float scale, float life) {
		Particle p;
		p.transform.scale = { scale, scale, scale };
		p.transform.rotate = { 0.0f, 0.0f, 0.0f };
		p.transform.translate = center;
		p.velocity = vel;
		p.lifeTime = life;
		p.currentTime = 0.0f;
		p.color = { 1.0f, 1.0f, 1.0f, 1.0f };
		p.blast = kind;
		out.push_back(p);
		};

	// 閃光コア
	make(kBlastFlash, { 0.0f, 0.0f, 0.0f }, 3.0f, 0.15f);

	// 火の玉
	for (int i = 0; i < 40; ++i) {
		Vector3 d = randomDir();
		float speed = 2.0f + d01(rng) * 4.0f;
		make(kBlastBall, { d.x * speed, d.y * speed, d.z * speed }, 0.6f + d01(rng) * 0.6f, 0.6f + d01(rng) * 0.6f);
	}

	// 火花
	for (int i = 0; i < 60; ++i) {
		Vector3 d = randomDir();
		float speed = 6.0f + d01(rng) * 8.0f;
		make(kBlastSpark, { d.x * speed, d.y * speed, d.z * speed }, 0.08f + d01(rng) * 0.07f, 0.8f + d01(rng) * 0.8f);
	}

	// 衝撃波リング
	for (int i = 0; i < 36; ++i) {
		float a = kTwoPi * i / 36.0f;
		make(kBlastRing, { std::cos(a) * 9.0f, 0.0f, std::sin(a) * 9.0f }, 0.25f, 0.5f);
	}
}

std::list<Particle> Emit(const Emitter& emitter, std::mt19937& randomEngine) {
	std::list<Particle> particles;
	for (uint32_t count = 0; count < emitter.count; ++count) {
		particles.push_back(MakeNewParticle(randomEngine, emitter.transform.translate));
	}
	return particles;
}

//現在時刻を取得
std::chrono::system_clock::time_point now = std::chrono::system_clock::now();
//ログファイルの名前にコンマ何秒入らないので、削って秒にする。
std::chrono::time_point<std::chrono::system_clock, std::chrono::seconds>
nowSeconds = std::chrono::time_point_cast<std::chrono::seconds>(now);
//日本時間（PCの設定時間）に変換
std::chrono::zoned_time localTime{ std::chrono::current_zone(), nowSeconds };
//formatを使って年月日_時分秒の文字列に変換
std::string dateString = std::format("{:%Y%m%d_%H%M%S}", localTime);
//時刻を使ってファイル名を作成
std::string logFilePath = std::string("log/") + dateString + ".log";
//ファイルを作って書き込む準備
std::ofstream logStream(logFilePath);
void Log(std::ostream& os, const std::string& message) {
	os << message << std::endl;
	OutputDebugStringA(message.c_str());
}

Microsoft::WRL::ComPtr<ID3D12Resource> CreateBufferResource(
	ID3D12Device* device,
	size_t sizeInBytes)
{
	D3D12_HEAP_PROPERTIES uploadHeapProperties{};
	uploadHeapProperties.Type = D3D12_HEAP_TYPE_UPLOAD;

	D3D12_RESOURCE_DESC resourceDesc{};
	resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
	resourceDesc.Width = sizeInBytes;
	resourceDesc.Height = 1;
	resourceDesc.DepthOrArraySize = 1;
	resourceDesc.MipLevels = 1;
	resourceDesc.SampleDesc.Count = 1;
	resourceDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

	Microsoft::WRL::ComPtr<ID3D12Resource> resource;

	HRESULT hr = device->CreateCommittedResource(
		&uploadHeapProperties,
		D3D12_HEAP_FLAG_NONE,
		&resourceDesc,
		D3D12_RESOURCE_STATE_GENERIC_READ,
		nullptr,
		IID_PPV_ARGS(resource.GetAddressOf()));

	assert(SUCCEEDED(hr));

	return resource;
}

DirectX::ScratchImage LoadTexture(const std::string& filePath)
{
	DirectX::ScratchImage image{};
	std::wstring filePathW = StringUtility::ConvertString(filePath);
	HRESULT hr = DirectX::LoadFromWICFile(filePathW.c_str(), DirectX::WIC_FLAGS_FORCE_SRGB, nullptr, image);
	assert(SUCCEEDED(hr));

	DirectX::ScratchImage mipImages{};
	hr = DirectX::GenerateMipMaps(image.GetImages(), image.GetImageCount(), image.GetMetadata(), DirectX::TEX_FILTER_SRGB, 0, mipImages);
	assert(SUCCEEDED(hr));

	return mipImages;
}

Microsoft::WRL::ComPtr<ID3D12Resource> CreateTextureResource(ID3D12Device* device, const DirectX::TexMetadata& metadata)
{
	D3D12_RESOURCE_DESC resourceDesc{};
	resourceDesc.Width = UINT(metadata.width);
	resourceDesc.Height = UINT(metadata.height);
	resourceDesc.MipLevels = UINT16(metadata.mipLevels);
	resourceDesc.DepthOrArraySize = UINT16(metadata.arraySize);
	resourceDesc.Format = metadata.format;
	resourceDesc.SampleDesc.Count = 1;
	resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION(metadata.dimension);

	D3D12_HEAP_PROPERTIES heapProperties{};
	heapProperties.Type = D3D12_HEAP_TYPE_CUSTOM;
	heapProperties.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_WRITE_BACK;
	heapProperties.MemoryPoolPreference = D3D12_MEMORY_POOL_L0;

	Microsoft::WRL::ComPtr<ID3D12Resource> resource;

	HRESULT hr = device->CreateCommittedResource(
		&heapProperties,
		D3D12_HEAP_FLAG_NONE,
		&resourceDesc,
		D3D12_RESOURCE_STATE_GENERIC_READ,
		nullptr,
		IID_PPV_ARGS(resource.GetAddressOf()));

	assert(SUCCEEDED(hr));

	return resource;
}

void UploadTextureData(ID3D12Resource* texture, const DirectX::ScratchImage& mipImages) {
	const DirectX::TexMetadata& metadata = mipImages.GetMetadata();
	for (size_t mipLevel = 0; mipLevel < metadata.mipLevels; ++mipLevel)
	{
		const DirectX::Image* img = mipImages.GetImage(mipLevel, 0, 0);
		HRESULT hr = texture->WriteToSubresource(
			UINT(mipLevel),
			nullptr,
			img->pixels,
			UINT(img->rowPitch),
			UINT(img->slicePitch)
		);
		assert(SUCCEEDED(hr));
	}
}

D3D12_CPU_DESCRIPTOR_HANDLE GetCPUDescriptorHandle(ID3D12DescriptorHeap* descriptorHeap, uint32_t descriptorSize, uint32_t index)
{
	D3D12_CPU_DESCRIPTOR_HANDLE handleCPU = descriptorHeap->GetCPUDescriptorHandleForHeapStart();
	handleCPU.ptr += (descriptorSize * index);
	return handleCPU;
}

D3D12_GPU_DESCRIPTOR_HANDLE GetGPUDescriptorHandle(ID3D12DescriptorHeap* descriptorHeap, uint32_t descriptorSize, uint32_t index)
{
	D3D12_GPU_DESCRIPTOR_HANDLE handleGPU = descriptorHeap->GetGPUDescriptorHandleForHeapStart();
	handleGPU.ptr += (descriptorSize * index);
	return handleGPU;
}

MaterialData LoadMaterialTemplateFile(const std::string& directoryPath, const std::string& filename) {
	MaterialData materialData;//構築するMaterialData
	std::string line;//ファイルから読んだ１行を格納するもの
	std::ifstream file(directoryPath + "/" + filename);//ファイルを開く
	assert(file.is_open());//とりあえず開かなかったら止める

	while (std::getline(file, line)) {
		std::string identifier;
		std::istringstream s(line);
		s >> identifier;

		//identifierに応じた処理
		if (identifier == "map_Kd") {
			std::string textureFilename;
			s >> textureFilename;
			//連続してファイルパスにする
			materialData.textureFilePath = directoryPath + "/" + textureFilename;
		}

	}


	return materialData;
}


ModelData LoadObjFile(const std::string& directoryPath, const std::string& filename)
{


	ModelData modelData;//構築するModelData
	std::vector<Vector4> positions;//位置
	std::vector<Vector3> normals;//法線
	std::vector<Vector2> texcoords;//テクスチャ座標
	std::string line;//ファイルから読んだ1行を格納するもの

	Assimp::Importer importer;
	std::string filePath = directoryPath + "/" + filename;
	const aiScene* scene = importer.ReadFile(filePath.c_str(), aiProcess_FlipWindingOrder | aiProcess_FlipUVs);
	assert(scene->HasMeshes());

	for (uint32_t meshIndex = 0; meshIndex < scene->mNumMeshes; ++meshIndex) {
		aiMesh* mesh = scene->mMeshes[meshIndex];
		assert(mesh->HasNormals());
		assert(mesh->HasTextureCoords(0));

		for (uint32_t faceIndex = 0; faceIndex < scene->mNumMeshes; ++faceIndex) {
			aiFace& face = mesh->mFaces[faceIndex];
			assert(face.mNumIndices == 3);

			for (uint32_t element = 0; element < face.mNumIndices; ++element) {
				uint32_t vertexIndex = face.mIndices[element];
				aiVector3D& position = mesh->mVertices[vertexIndex];
				aiVector3D& normal = mesh->mNormals[vertexIndex];
				aiVector3D& texcoord = mesh->mTextureCoords[0][vertexIndex];
				VertexData vertex;
				vertex.position = { position.x,position.y,position.z,1.0f };
				vertex.normal = { normal.x, normal.y, normal.z };
				vertex.texcoord = { texcoord.x,texcoord.y };

				vertex.position.x *= -1.0f;
				vertex.normal.x *= -1.0f;
				modelData.vertices.push_back(vertex);

				for (uint32_t materialIndex = 0; materialIndex < scene->mNumMaterials; ++materialIndex) {
					aiMaterial* material = scene->mMaterials[materialIndex];
					if (material->GetTextureCount(aiTextureType_DIFFUSE) != 0) {
						aiString textureFilePath;
						material->GetTexture(aiTextureType_DIFFUSE, 0, &textureFilePath);
						modelData.material.textureFilePath = directoryPath + "/" + textureFilePath.C_Str();
					}
				}
			}
		}
	}

	std::ifstream file(directoryPath + "/" + filename);//ファイルを開く
	assert(file.is_open());//とりあえず開けなかったら止める

	while (std::getline(file, line)) {
		std::string identifier;
		std::istringstream s(line);
		s >> identifier;//先頭の識別子を読む
		//indentifierに応じた処理

		if (identifier == "v") {
			Vector4 position;
			s >> position.x >> position.y >> position.z;
			position.x *= -1.0f;
			position.w = 1.0f;
			positions.push_back(position);
		}
		else if (identifier == "vt") {
			Vector2 texcoord;
			s >> texcoord.x >> texcoord.y;
			texcoord.y = 1.0f - texcoord.y;
			texcoords.push_back(texcoord);
		}
		else if (identifier == "vn") {
			Vector3 normal;
			s >> normal.x >> normal.y >> normal.z;
			normal.x *= -1.0f;
			normals.push_back(normal);
		}
		else if (identifier == "f") {
			VertexData triangle[3];
			//面は三角形限定。その他は未対応
			for (int32_t faceVertex = 0; faceVertex < 3; ++faceVertex) {
				std::string vertexDefinition;
				s >> vertexDefinition;
				//頂点の要素へのIndexは「位置/UV/法線」で格納されているので、分解してIndexを取得する
				std::istringstream v(vertexDefinition);
				uint32_t elementIndices[3];
				for (int32_t element = 0; element < 3; ++element) {
					std::string index;
					std::getline(v, index, '/');//区切りでインデックスを読んでいく
					elementIndices[element] = std::stoi(index);
				}
				//要素へのIndexから、実際の要素の熱尾威を所得して、頂点を構築する
				Vector4 position = positions[elementIndices[0] - 1];
				Vector2 texcoord = texcoords[elementIndices[1] - 1];
				Vector3 normal = normals[elementIndices[2] - 1];
				VertexData vertex = { position,texcoord,normal };
				modelData.vertices.push_back(vertex);

				triangle[faceVertex] = { position,texcoord,normal };
			}
			modelData.vertices.push_back(triangle[2]);
			modelData.vertices.push_back(triangle[1]);
			modelData.vertices.push_back(triangle[0]);
		}
		else if (identifier == "mtllib") {
			//materialTemplateLibraryファイルの名前を取得する
			std::string materialFilename;
			s >> materialFilename;
			//基本的にobjファイルと同一階層にmtlは存在させるので、ディレクトリ名トファイル名を渡す
			modelData.material = LoadMaterialTemplateFile(directoryPath, materialFilename);
		}


	}
	return modelData;
}

SoundData SoundLoadWave(const char* filename)
{
	std::ifstream file;
	file.open(filename, std::ios_base::binary);
	assert(file.is_open());

	RiffHeader riff;
	file.read((char*)&riff, sizeof(riff));
	if (strncmp(riff.chunk.id, "RIFF", 4) != 0) {
		assert(0);
	}

	if (strncmp(riff.type, "WAVE", 4) != 0) {
		assert(0);
	}

	FormatChunk format = {};
	file.read((char*)&format, sizeof(ChunkHeader));
	if (strncmp(format.chunk.id, "fmt ", 4) != 0) {
		assert(0);
	}
	assert(format.chunk.size <= sizeof(format.fmt));
	file.read((char*)&format.fmt, format.chunk.size);

	ChunkHeader data;
	file.read((char*)&data, sizeof(data));
	if (strncmp(data.id, "JUNK", 4) == 0) {
		file.seekg(data.size, std::ios_base::cur);
		file.read((char*)&data, sizeof(data));
	}

	if (strncmp(data.id, "data", 4) != 0) {
		assert(0);
	}
	char* pBuffer = new char[data.size];
	file.read(pBuffer, data.size);
	file.close();

	SoundData soundData = {};
	soundData.wfex = format.fmt;
	soundData.pBuffer = reinterpret_cast<BYTE*>(pBuffer);
	soundData.bufferSize = data.size;
	return soundData;
}

void SoundUnload(SoundData* soundData) {
	delete[]soundData->pBuffer;
	soundData->pBuffer = 0;
	soundData->bufferSize = 0;
	soundData->wfex = {};
}

void SoundPlayWave(IXAudio2* xAudio2, const SoundData& soundData) {
	HRESULT hr;
	IXAudio2SourceVoice* pSourceVoice = nullptr;
	hr = xAudio2->CreateSourceVoice(&pSourceVoice, &soundData.wfex);
	assert(SUCCEEDED(hr));

	XAUDIO2_BUFFER buf{};
	buf.pAudioData = soundData.pBuffer;
	buf.AudioBytes = soundData.bufferSize;
	buf.Flags = XAUDIO2_END_OF_STREAM;

	hr = pSourceVoice->SubmitSourceBuffer(&buf);
	hr = pSourceVoice->Start();
}

// Windowsアプリケーションのエントリーポイント（main関数）
int WINAPI WinMain(_In_ HINSTANCE, _In_opt_ HINSTANCE, _In_ LPSTR, _In_ int) {
	D3DResourceLeakChecker leakCheck;
	CoInitializeEx(0, COINIT_MULTITHREADED);

	WinApp* winApp = nullptr;
	winApp = new WinApp();
	winApp->Initialize();
	HWND hwnd = winApp->GetHwnd();

	Input* input = nullptr;
	input = new Input();
	input->Initialize(winApp);
	input->Update();




	MSG msg{};
	//ログのディレクトリに関する操作を行うライブラリ
	std::filesystem::create_directory("logs");

	DirectXCommon* dxCommon = nullptr;
	dxCommon = new DirectXCommon();
	dxCommon->Initialize(winApp);

	// DirectXCommonが持つオブジェクトへのアクセス用（所有はしない）
	ID3D12Device* device = dxCommon->GetDevice();
	ID3D12GraphicsCommandList* commandList = dxCommon->GetCommandList();
	ID3D12DescriptorHeap* srvDescriptorHeap = dxCommon->GetSrvDescriptorHeap();
	HRESULT hr = S_OK;

	D3D12_DESCRIPTOR_RANGE descriptorRange[1] = {};
	descriptorRange[0].BaseShaderRegister = 0;
	descriptorRange[0].NumDescriptors = 1;
	descriptorRange[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
	descriptorRange[0].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

	D3D12_DESCRIPTOR_RANGE descriptorRangeForInstancing[1] = {};
	descriptorRangeForInstancing[0].BaseShaderRegister = 0;
	descriptorRangeForInstancing[0].NumDescriptors = 1;
	descriptorRangeForInstancing[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
	descriptorRangeForInstancing[0].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;



	D3D12_ROOT_SIGNATURE_DESC descriptionRootSignature{};
	descriptionRootSignature.Flags =
		D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

	// 最初から要素数「2」の配列として正しく定義する
	D3D12_ROOT_PARAMETER rootParameters[7] = {};

	// 【0番】: マテリアル用 (Pixel Shader の b0 レジスタ)
	rootParameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
	rootParameters[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	rootParameters[0].Descriptor.ShaderRegister = 0;

	// 【1番】: WVP行列用 (Vertex Shader の b1 レジスタ)
	rootParameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
	rootParameters[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX; // 頂点シェーダー用に変更
	rootParameters[1].Descriptor.ShaderRegister = 1;                   // レジスタ番号を「1」に変更

	rootParameters[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
	rootParameters[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	rootParameters[2].DescriptorTable.pDescriptorRanges = descriptorRange;
	rootParameters[2].DescriptorTable.NumDescriptorRanges = _countof(descriptorRange);

	rootParameters[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
	rootParameters[3].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	rootParameters[3].Descriptor.ShaderRegister = 1;

	rootParameters[4].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
	rootParameters[4].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	rootParameters[4].Descriptor.ShaderRegister = 2;

	rootParameters[5].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
	rootParameters[5].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	rootParameters[5].Descriptor.ShaderRegister = 3;

	rootParameters[6].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
	rootParameters[6].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	rootParameters[6].Descriptor.ShaderRegister = 4;

	D3D12_STATIC_SAMPLER_DESC staticSamplers[1] = {};
	staticSamplers[0].Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
	staticSamplers[0].AddressU = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
	staticSamplers[0].AddressV = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
	staticSamplers[0].AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
	staticSamplers[0].ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
	staticSamplers[0].MaxLOD = D3D12_FLOAT32_MAX;
	staticSamplers[0].ShaderRegister = 0;
	staticSamplers[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	descriptionRootSignature.pStaticSamplers = staticSamplers;
	descriptionRootSignature.NumStaticSamplers = _countof(staticSamplers);

	descriptionRootSignature.pParameters = rootParameters;
	descriptionRootSignature.NumParameters = _countof(rootParameters); // これで「2」が正しく渡る




	Microsoft::WRL::ComPtr<ID3D12Resource> wvpResource = CreateBufferResource(device, sizeof(ParticleForrGPU));

	TransformationMatrix* wvpData = nullptr;
	wvpResource->Map(0, nullptr, reinterpret_cast<void**>(&wvpData));
	wvpData->WVP = MakeIdentity4x4();
	wvpData->World = MakeIdentity4x4();
	wvpData->WorldInverseTranspose = MakeIdentity4x4();

	Microsoft::WRL::ComPtr<ID3DBlob>signatureBlob = nullptr;
	Microsoft::WRL::ComPtr<ID3DBlob>errorBlob = nullptr;
	hr = D3D12SerializeRootSignature(&descriptionRootSignature,
		D3D_ROOT_SIGNATURE_VERSION_1, &signatureBlob, &errorBlob);
	if (FAILED(hr)) {
		Logger::Log(reinterpret_cast<char*>(errorBlob->GetBufferPointer()));
		assert(false);
	}
	Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature = nullptr;
	hr = device->CreateRootSignature(0,
		signatureBlob->GetBufferPointer(),
		signatureBlob->GetBufferSize(),
		IID_PPV_ARGS(&rootSignature));


	// パーティクル用のルートパラメータを作成
	D3D12_ROOT_PARAMETER rootParametersForParticle[4] = {};
	rootParametersForParticle[0] = rootParameters[0];  // マテリアル (PS b0)
	rootParametersForParticle[2] = rootParameters[2];  // テクスチャ (PS t0)
	rootParametersForParticle[3] = rootParameters[3];  // ライト (PS b1)

	// 【1番】だけ StructuredBuffer(SRV) をVertexShaderのt0で使う形に変更
	rootParametersForParticle[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
	rootParametersForParticle[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
	rootParametersForParticle[1].DescriptorTable.pDescriptorRanges = descriptorRangeForInstancing;
	rootParametersForParticle[1].DescriptorTable.NumDescriptorRanges = _countof(descriptorRangeForInstancing);

	D3D12_ROOT_SIGNATURE_DESC descriptionRootSignatureForParticle{};
	descriptionRootSignatureForParticle.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
	descriptionRootSignatureForParticle.pParameters = rootParametersForParticle;
	descriptionRootSignatureForParticle.NumParameters = _countof(rootParametersForParticle);
	descriptionRootSignatureForParticle.pStaticSamplers = staticSamplers;
	descriptionRootSignatureForParticle.NumStaticSamplers = _countof(staticSamplers);

	Microsoft::WRL::ComPtr<ID3DBlob> signatureBlobForParticle = nullptr;
	Microsoft::WRL::ComPtr<ID3DBlob> errorBlobForParticle = nullptr;
	hr = D3D12SerializeRootSignature(&descriptionRootSignatureForParticle,
		D3D_ROOT_SIGNATURE_VERSION_1, &signatureBlobForParticle, &errorBlobForParticle);
	if (FAILED(hr)) {
		Logger::Log(reinterpret_cast<char*>(errorBlobForParticle->GetBufferPointer()));
		assert(false);
	}
	Microsoft::WRL::ComPtr<ID3D12RootSignature> particleRootSignature = nullptr;
	hr = device->CreateRootSignature(0,
		signatureBlobForParticle->GetBufferPointer(),
		signatureBlobForParticle->GetBufferSize(),
		IID_PPV_ARGS(&particleRootSignature));
	assert(SUCCEEDED(hr));

	D3D12_BLEND_DESC blendDesc{};
	blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
	blendDesc.RenderTarget[0].BlendEnable = TRUE;
	blendDesc.RenderTarget[0].SrcBlend =
		D3D12_BLEND_SRC_ALPHA;//ノーマル 
	//D3D12_BLEND_SRC_ALPHA;//減算合成
	blendDesc.RenderTarget[0].BlendOp =
		D3D12_BLEND_OP_ADD;//ノーマル
	//D3D12_BLEND_OP_REV_SUBTRACT;//減算合成
	blendDesc.RenderTarget[0].DestBlend =
		D3D12_BLEND_INV_SRC_ALPHA;//ノーマル 
	//D3D12_BLEND_ONE;//減算合成
	blendDesc.RenderTarget[0].SrcBlendAlpha = D3D12_BLEND_ONE;
	blendDesc.RenderTarget[0].BlendOpAlpha = D3D12_BLEND_OP_ADD;
	blendDesc.RenderTarget[0].DestBlendAlpha = D3D12_BLEND_ZERO;

	D3D12_RASTERIZER_DESC rasterizerDesc{};
	rasterizerDesc.CullMode = D3D12_CULL_MODE_BACK;
	rasterizerDesc.FillMode = D3D12_FILL_MODE_SOLID;



	D3D12_INPUT_ELEMENT_DESC inputElementDesc[] = {
	{
		"POSITION",
		0,
		DXGI_FORMAT_R32G32B32A32_FLOAT,
		0,
		D3D12_APPEND_ALIGNED_ELEMENT,
		D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,
		0
	}
	};




	D3D12_INPUT_ELEMENT_DESC inputElementDescs[3] = {};
	inputElementDescs[0].SemanticName = "POSITION";
	inputElementDescs[0].SemanticIndex = 0;
	inputElementDescs[0].Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
	inputElementDescs[0].AlignedByteOffset = D3D12_APPEND_ALIGNED_ELEMENT;
	inputElementDescs[1].SemanticName = "TEXCOORD";
	inputElementDescs[1].SemanticIndex = 0;
	inputElementDescs[1].Format = DXGI_FORMAT_R32G32_FLOAT;
	inputElementDescs[1].AlignedByteOffset = D3D12_APPEND_ALIGNED_ELEMENT;
	inputElementDescs[2].SemanticName = "NORMAL";
	inputElementDescs[2].SemanticIndex = 0;
	inputElementDescs[2].Format = DXGI_FORMAT_R32G32B32_FLOAT;
	inputElementDescs[2].AlignedByteOffset = D3D12_APPEND_ALIGNED_ELEMENT;
	D3D12_INPUT_LAYOUT_DESC inputLayoutDesc{};
	inputLayoutDesc.pInputElementDescs = inputElementDescs;
	inputLayoutDesc.NumElements = _countof(inputElementDescs);

	D3D12_GRAPHICS_PIPELINE_STATE_DESC graphicsPipelineStareDesc{};
	graphicsPipelineStareDesc.pRootSignature = rootSignature.Get();
	graphicsPipelineStareDesc.InputLayout = inputLayoutDesc;
	Microsoft::WRL::ComPtr<IDxcBlob> vertexShaderBlob = dxCommon->CompileShader(L"resources/shaders/Object3d.VS.hlsl", L"vs_6_0");
	assert(vertexShaderBlob != nullptr);
	Microsoft::WRL::ComPtr<IDxcBlob> pixelShaderBlob = dxCommon->CompileShader(L"resources/shaders/Object3d.PS.hlsl", L"ps_6_0");
	assert(pixelShaderBlob != nullptr);

	graphicsPipelineStareDesc.VS = { vertexShaderBlob->GetBufferPointer(), vertexShaderBlob->GetBufferSize() };
	graphicsPipelineStareDesc.PS = { pixelShaderBlob->GetBufferPointer(), pixelShaderBlob->GetBufferSize() };

	graphicsPipelineStareDesc.BlendState = blendDesc;
	graphicsPipelineStareDesc.RasterizerState = rasterizerDesc;

	graphicsPipelineStareDesc.NumRenderTargets = 1;
	graphicsPipelineStareDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;

	graphicsPipelineStareDesc.PrimitiveTopologyType =
		D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

	graphicsPipelineStareDesc.SampleDesc.Count = 1;
	graphicsPipelineStareDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;

	uint32_t kSubdivision = 16;
	const uint32_t vertexCount = kSubdivision * kSubdivision * 6;

	/*ID3D12Resource* vertexResource = CreateBufferResource(device, sizeof(VertexData) * vertexCount);
	D3D12_VERTEX_BUFFER_VIEW vertexBufferView{};
	vertexBufferView.BufferLocation = vertexResource->GetGPUVirtualAddress();
	vertexBufferView.SizeInBytes = sizeof(VertexData) * vertexCount;
	vertexBufferView.StrideInBytes = sizeof(VertexData);*/

	// 球体専用の頂点リソースを新規に作る（モデルやスプライトとは別バッファ）
	Microsoft::WRL::ComPtr<ID3D12Resource> vertexResourceSphere = CreateBufferResource(device, sizeof(VertexData) * vertexCount);
	D3D12_VERTEX_BUFFER_VIEW vertexBufferViewSphere{};
	vertexBufferViewSphere.BufferLocation = vertexResourceSphere->GetGPUVirtualAddress();
	vertexBufferViewSphere.SizeInBytes = sizeof(VertexData) * vertexCount;
	vertexBufferViewSphere.StrideInBytes = sizeof(VertexData);

	// 球体の頂点データを書き込む（もともとコメントアウトされていた生成処理を復活）
	VertexData* vertexDataSphere = nullptr;
	vertexResourceSphere->Map(0, nullptr, reinterpret_cast<void**>(&vertexDataSphere));

	const float kLonEvery = float(M_PI) * 2.0f / float(kSubdivision); // 経度方向の1分割あたりの角度
	const float kLatEvery = float(M_PI) / float(kSubdivision);        // 緯度方向の1分割あたりの角度

	for (uint32_t latIndex = 0; latIndex < kSubdivision; ++latIndex) {
		float lat = -float(M_PI) / 2.0f + kLatEvery * latIndex; // 現在の緯度

		for (uint32_t lonIndex = 0; lonIndex < kSubdivision; ++lonIndex) {
			uint32_t start = (latIndex * kSubdivision + lonIndex) * 6;
			float lon = lonIndex * kLonEvery; // 現在の経度

			float u = float(lonIndex) / float(kSubdivision);
			float v = 1.0f - float(latIndex) / float(kSubdivision);
			float uStep = 1.0f / float(kSubdivision);
			float vStep = 1.0f / float(kSubdivision);

			// a: 基準点 (lat, lon)
			vertexDataSphere[start].position = { cosf(lat) * cosf(lon), sinf(lat), cosf(lat) * sinf(lon), 1.0f };
			vertexDataSphere[start].texcoord = { u, v };
			vertexDataSphere[start].normal = { vertexDataSphere[start].position.x, vertexDataSphere[start].position.y, vertexDataSphere[start].position.z };

			// b: (lat + Δlat, lon)
			vertexDataSphere[start + 1].position = { cosf(lat + kLatEvery) * cosf(lon), sinf(lat + kLatEvery), cosf(lat + kLatEvery) * sinf(lon), 1.0f };
			vertexDataSphere[start + 1].texcoord = { u, v - vStep };
			vertexDataSphere[start + 1].normal = { vertexDataSphere[start + 1].position.x, vertexDataSphere[start + 1].position.y, vertexDataSphere[start + 1].position.z };

			// c: (lat, lon + Δlon)
			vertexDataSphere[start + 2].position = { cosf(lat) * cosf(lon + kLonEvery), sinf(lat), cosf(lat) * sinf(lon + kLonEvery), 1.0f };
			vertexDataSphere[start + 2].texcoord = { u + uStep, v };
			vertexDataSphere[start + 2].normal = { vertexDataSphere[start + 2].position.x, vertexDataSphere[start + 2].position.y, vertexDataSphere[start + 2].position.z };

			// 2枚目の三角形は a,b,c で作った点(c,b)を使い回す
			vertexDataSphere[start + 3] = vertexDataSphere[start + 2]; // c
			vertexDataSphere[start + 4] = vertexDataSphere[start + 1]; // b

			// d: (lat + Δlat, lon + Δlon)
			vertexDataSphere[start + 5].position = { cosf(lat + kLatEvery) * cosf(lon + kLonEvery), sinf(lat + kLatEvery), cosf(lat + kLatEvery) * sinf(lon + kLonEvery), 1.0f };
			vertexDataSphere[start + 5].texcoord = { u + uStep, v - vStep };
			vertexDataSphere[start + 5].normal = { vertexDataSphere[start + 5].position.x, vertexDataSphere[start + 5].position.y, vertexDataSphere[start + 5].position.z };
		}
	}

	//モデル読み込み
	ModelData modelData = LoadObjFile("resources", "plane.obj");
	//頂点リソースを作る
	Microsoft::WRL::ComPtr<ID3D12Resource> vertexResource =
		CreateBufferResource(device, sizeof(VertexData) * modelData.vertices.size());
	//頂点バッファビューを作成する
	D3D12_VERTEX_BUFFER_VIEW vertexBufferView{};
	vertexBufferView.BufferLocation = vertexResource->GetGPUVirtualAddress();//リソースの先頭のアドレスから使う
	vertexBufferView.SizeInBytes = UINT(sizeof(VertexData) * modelData.vertices.size());//使用するリソースサイズは頂点サイズ
	vertexBufferView.StrideInBytes = sizeof(VertexData);//１頂点あたりのサイズ

	//頂点リソースにデータを書き込む
	VertexData* vertexData = nullptr;
	vertexResource->Map(0, nullptr, reinterpret_cast<void**>(&vertexData));//書き込むためのアドレスを取得
	std::memcpy(vertexData, modelData.vertices.data(), sizeof(VertexData) * modelData.vertices.size());//頂点データをリソースにコピー

	const uint32_t descriptorSizeSRV = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
	const uint32_t descriptorSizeRTV = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
	const uint32_t descriptorSizeDSV = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);

	//terrain
	ModelData modelData2 = LoadObjFile("resources", "terrain.obj");
	Microsoft::WRL::ComPtr<ID3D12Resource>vertexResource2 = CreateBufferResource(device, sizeof(VertexData) * modelData2.vertices.size());
	D3D12_VERTEX_BUFFER_VIEW vertexBufferView2{};
	vertexBufferView2.BufferLocation = vertexResource2->GetGPUVirtualAddress();
	vertexBufferView2.SizeInBytes = UINT(sizeof(VertexData) * modelData2.vertices.size());
	vertexBufferView2.StrideInBytes = sizeof(VertexData);
	VertexData* vertexData2 = nullptr;
	vertexResource2->Map(0, nullptr, reinterpret_cast<void**>(&vertexData2));
	std::memcpy(vertexData2, modelData2.vertices.data(), sizeof(VertexData) * modelData2.vertices.size());

	DirectX::ScratchImage mipImages3 = DirectXCommon::LoadTexture(modelData2.material.textureFilePath);
	const DirectX::TexMetadata& metadata3 = mipImages3.GetMetadata();
	Microsoft::WRL::ComPtr<ID3D12Resource> textureResource3 = CreateTextureResource(device, metadata3);
	dxCommon->UploadTextureData(textureResource3, mipImages3);

	D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc3{};
	srvDesc3.Format = metadata3.format;
	srvDesc3.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	srvDesc3.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
	srvDesc3.Texture2D.MipLevels = UINT(metadata3.mipLevels);
	device->CreateShaderResourceView(textureResource3.Get(), &srvDesc3,
		GetCPUDescriptorHandle(srvDescriptorHeap, descriptorSizeSRV, 5));
	D3D12_GPU_DESCRIPTOR_HANDLE textureSrvHandleGPU3 =
		GetGPUDescriptorHandle(srvDescriptorHeap, descriptorSizeSRV, 5);

	// Material
	Microsoft::WRL::ComPtr<ID3D12Resource> materialResource2 = CreateBufferResource(device, sizeof(Material));
	Material* materialData2 = nullptr;
	materialResource2->Map(0, nullptr, reinterpret_cast<void**>(&materialData2));
	materialData2->color = { 1.0f, 1.0f, 1.0f, 1.0f };
	materialData2->enableLighting = true;
	materialData2->specularType = 0;
	materialData2->shininess = 40.0f;
	materialData2->uvTransform = MakeIdentity4x4();

	// TransformationMatrix
	Transform transform2{ { 1.0f,1.0f,1.0f },{ 0.0f,0.0f,0.0f },{ -2.5f,2.0f,0.0f } };
	Microsoft::WRL::ComPtr<ID3D12Resource> wvpResource2 = CreateBufferResource(device, sizeof(TransformationMatrix));
	TransformationMatrix* wvpData2 = nullptr;
	wvpResource2->Map(0, nullptr, reinterpret_cast<void**>(&wvpData2));
	wvpData2->WVP = MakeIdentity4x4();
	wvpData2->World = MakeIdentity4x4();
	wvpData2->WorldInverseTranspose = MakeIdentity4x4();

	//vertexResource->Map(0, nullptr, reinterpret_cast<void**>(&vertexData));
	////左下
	//vertexData[0].position = { -0.5f,-0.5f,0.0f,1.0f };
	//vertexData[0].texcoord = { 0.0f, 1.0f };
	////上
	//vertexData[1].position = { 0.0f,0.5f,0.0f,1.0f };
	//vertexData[1].texcoord = { 0.5f,0.0f };
	////右上
	//vertexData[2].position = { 0.5f,-0.5f,0.0f,1.0f };
	//vertexData[2].texcoord = { 1.0f,1.0f };

	//vertexData[3].position = { -0.5f,-0.5f,0.5f,1.0f };
	//vertexData[3].texcoord = { 0.0f,1.0f };

	//vertexData[4].position = { 0.0f,0.0f,0.0f,1.0f };
	//vertexData[4].texcoord = { 0.5f,0.0f };

	//vertexData[5].position = { 0.5f,-0.5f,-0.5f,1.0f };
	//vertexData[5].texcoord = { 1.0f,1.0f };



	//平面モデル
	Microsoft::WRL::ComPtr<ID3D12Resource> materialResource = CreateBufferResource(device, sizeof(Material));
	Material* materialData = nullptr;
	materialResource->Map(0, nullptr, reinterpret_cast<void**>(&materialData));
	materialData->color = Vector4(1.0f, 0.0f, 0.0f, 1.0f);
	materialData->enableLighting = true;
	materialData->specularType = 0;
	materialData->shininess = 40.0f;
	materialData->uvTransform = MakeIdentity4x4();


	Microsoft::WRL::ComPtr<ID3D12Resource> pointLightResource = CreateBufferResource(device, sizeof(PointLight));
	PointLight* pointLightData = nullptr;
	pointLightResource->Map(0, nullptr, reinterpret_cast<void**>(&pointLightData));
	pointLightData->color = { 1.0f, 1.0f, 1.0f, 1.0f };
	pointLightData->position = { 0.0f, 2.0f, 0.0f };
	pointLightData->intensity = 1.0f;

	//球体
	Microsoft::WRL::ComPtr<ID3D12Resource> directionalLightResource = CreateBufferResource(device, sizeof(DirectionalLight));
	DirectionalLight* directionalLightData = nullptr;
	directionalLightResource->Map(0, nullptr, reinterpret_cast<void**>(&directionalLightData));
	directionalLightData->color = { 1.0f, 1.0f, 1.0f, 1.0f };
	directionalLightData->direction = { 1.0f, -1.0f, 1.0f };
	directionalLightData->intensity = 1.0f;


	//球体マテリアル
	Microsoft::WRL::ComPtr<ID3D12Resource> materialResourceSphere = CreateBufferResource(device, sizeof(Material));
	Material* materialDataSphere = nullptr;
	materialResourceSphere->Map(0, nullptr, reinterpret_cast<void**>(&materialDataSphere));
	materialDataSphere->color = { 1.0f, 1.0f, 1.0f, 1.0f };
	materialDataSphere->enableLighting = true;
	materialDataSphere->specularType = 0;
	materialDataSphere->shininess = 40.0f;
	materialDataSphere->uvTransform = MakeIdentity4x4();



	/*ID3D12Resource* CreateBufferResource(ID3D12Device * device, size_t sizeinBytes);*/



	DirectX::ScratchImage mipImages = DirectXCommon::LoadTexture("resources/uvChecker.png");
	const DirectX::TexMetadata& metadata = mipImages.GetMetadata();
	Microsoft::WRL::ComPtr<ID3D12Resource> textureResource = CreateTextureResource(device, metadata);
	dxCommon->UploadTextureData(textureResource, mipImages);

	// 1256行目の直前
	DirectX::ScratchImage mipImages2 = DirectXCommon::LoadTexture(modelData.material.textureFilePath);
	const DirectX::TexMetadata& metadata2 = mipImages2.GetMetadata();
	Microsoft::WRL::ComPtr<ID3D12Resource> textureResource2 = CreateTextureResource(device, metadata2);
	dxCommon->UploadTextureData(textureResource2, mipImages2);

	SoundData soundData1 = SoundLoadWave("sounds/Alarm01.wav");

	D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc{};
	srvDesc.Format = metadata.format;
	srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
	srvDesc.Texture2D.MipLevels = UINT(metadata.mipLevels);

	D3D12_CPU_DESCRIPTOR_HANDLE textureSrvHandleCPU = srvDescriptorHeap->GetCPUDescriptorHandleForHeapStart();
	D3D12_GPU_DESCRIPTOR_HANDLE textureSrvHandleGPU = srvDescriptorHeap->GetGPUDescriptorHandleForHeapStart();

	textureSrvHandleCPU.ptr += device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
	textureSrvHandleGPU.ptr += device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

	device->CreateShaderResourceView(textureResource.Get(), &srvDesc, textureSrvHandleCPU);

	D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc2{};
	srvDesc2.Format = metadata2.format;
	srvDesc2.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	srvDesc2.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
	srvDesc2.Texture2D.MipLevels = UINT(metadata2.mipLevels);



	//particle描画
	DirectX::ScratchImage mipImagesParticle = DirectXCommon::LoadTexture("resources/circle.png");
	const DirectX::TexMetadata& metadataParticle = mipImagesParticle.GetMetadata();
	Microsoft::WRL::ComPtr<ID3D12Resource> textureResourceParticle = CreateTextureResource(device, metadataParticle);
	dxCommon->UploadTextureData(textureResourceParticle, mipImagesParticle);

	D3D12_SHADER_RESOURCE_VIEW_DESC srvDescParticle{};
	srvDescParticle.Format = metadataParticle.format;
	srvDescParticle.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	srvDescParticle.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
	srvDescParticle.Texture2D.MipLevels = UINT(metadataParticle.mipLevels);

	device->CreateShaderResourceView(
		textureResourceParticle.Get(), &srvDescParticle,
		GetCPUDescriptorHandle(srvDescriptorHeap, descriptorSizeSRV, 4));
	D3D12_GPU_DESCRIPTOR_HANDLE textureSrvHandleGPUParticle =
		GetGPUDescriptorHandle(srvDescriptorHeap, descriptorSizeSRV, 4);


	D3D12_CPU_DESCRIPTOR_HANDLE textureSrvHandleCPU2 = GetCPUDescriptorHandle(srvDescriptorHeap, descriptorSizeSRV, 2);
	D3D12_GPU_DESCRIPTOR_HANDLE textureSrvHandleGPU2 = GetGPUDescriptorHandle(srvDescriptorHeap, descriptorSizeSRV, 2);
	device->CreateShaderResourceView(textureResource2.Get(), &srvDesc2, textureSrvHandleCPU2);

	Transform transform;
	transform.scale = { 1.0f, 1.0f, 1.0f }; // 等倍
	transform.rotate = { 0.0f, 0.0f, 0.0f }; // 回転なし
	transform.translate = { 0.0f, 0.0f, 0.0f }; // 原点
	Matrix4x4 worldMatrix = MakeAffineMatrix(transform.scale, transform.rotate, transform.translate);

	//Transformと定点バッファ
	// モデルと重ならないように少し横（x方向）にずらして配置
	Transform transformSphere{ { 1.0f,1.0f,1.0f },{ 0.0f,0.0f,0.0f },{ 2.5f,0.0f,0.0f } };

	Microsoft::WRL::ComPtr<ID3D12Resource> wvpResourceSphere = CreateBufferResource(device, sizeof(TransformationMatrix));
	TransformationMatrix* wvpDataSphere = nullptr;
	wvpResourceSphere->Map(0, nullptr, reinterpret_cast<void**>(&wvpDataSphere));
	wvpDataSphere->WVP = MakeIdentity4x4();
	wvpDataSphere->World = MakeIdentity4x4();
	wvpDataSphere->WorldInverseTranspose = MakeIdentity4x4();

	Transform cameraTransform{ { 1.0f,1.0f,1.0f },{ std::numbers::pi_v<float> / 3.0f,0.0f,0.0f },{ 0.0f,23.0f,-10.0f } };
	Microsoft::WRL::ComPtr<ID3D12Resource> cameraResource =
		CreateBufferResource(device, sizeof(CameraForGPU));
	CameraForGPU* cameraData = nullptr;
	cameraResource->Map(0, nullptr, reinterpret_cast<void**>(&cameraData));
	cameraData->worldPosition = cameraTransform.translate;


	Matrix4x4 projectionMatrix = MakePerspectiveFovMatrix(0.45f, static_cast<float>(WinApp::kClientWidth) / WinApp::kClientHeight, 0.1f, 100.0f);

	worldMatrix = MakeAffineMatrix(transform.scale, transform.rotate, transform.translate);
	Matrix4x4 cameraMatrix = MakeAffineMatrix(cameraTransform.scale, cameraTransform.rotate, cameraTransform.translate);
	Matrix4x4 viewMatrix = Inverse(cameraMatrix);
	Matrix4x4 worldViewProjectionMatrix = Multiply(worldMatrix, Multiply(viewMatrix, projectionMatrix));


	D3D12_DEPTH_STENCIL_DESC depthStencilDesc{};
	depthStencilDesc.DepthEnable = true;
	depthStencilDesc.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
	depthStencilDesc.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;

	graphicsPipelineStareDesc.DepthStencilState = depthStencilDesc;
	graphicsPipelineStareDesc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;

	Microsoft::WRL::ComPtr<ID3D12PipelineState>  graphicsPipelineState = nullptr;
	hr = device->CreateGraphicsPipelineState(&graphicsPipelineStareDesc, IID_PPV_ARGS(&graphicsPipelineState));
	assert(SUCCEEDED(hr));

	//（パーティクル用）
	Microsoft::WRL::ComPtr<IDxcBlob> particleVSBlob = dxCommon->CompileShader(L"resources/shaders/Particle.VS.hlsl", L"vs_6_0");
	Microsoft::WRL::ComPtr<IDxcBlob> particlePSBlob = dxCommon->CompileShader(L"resources/shaders/Particle.PS.hlsl", L"ps_6_0");

	D3D12_GRAPHICS_PIPELINE_STATE_DESC particlePsoDesc = graphicsPipelineStareDesc; // 他の設定は流用
	particlePsoDesc.pRootSignature = particleRootSignature.Get();
	particlePsoDesc.VS = { particleVSBlob->GetBufferPointer(), particleVSBlob->GetBufferSize() };
	particlePsoDesc.PS = { particlePSBlob->GetBufferPointer(), particlePSBlob->GetBufferSize() };

	particlePsoDesc.BlendState.RenderTarget[0].SrcBlend = D3D12_BLEND_SRC_ALPHA;
	particlePsoDesc.BlendState.RenderTarget[0].DestBlend = D3D12_BLEND_ONE;       // 加算
	particlePsoDesc.BlendState.RenderTarget[0].BlendOp = D3D12_BLEND_OP_ADD;
	particlePsoDesc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO; // 重なりで欠けない

	Microsoft::WRL::ComPtr<ID3D12PipelineState> particlePipelineState = nullptr;
	hr = device->CreateGraphicsPipelineState(&particlePsoDesc, IID_PPV_ARGS(&particlePipelineState));
	assert(SUCCEEDED(hr));

	Microsoft::WRL::ComPtr<ID3D12Resource> vertexResourceSprite = CreateBufferResource(device, sizeof(VertexData) * 6);
	D3D12_VERTEX_BUFFER_VIEW vertexBufferViewSprite{};
	vertexBufferViewSprite.BufferLocation = vertexResourceSprite->GetGPUVirtualAddress();
	vertexBufferViewSprite.SizeInBytes = sizeof(VertexData) * 6;
	vertexBufferViewSprite.StrideInBytes = sizeof(VertexData);

	VertexData* vertexDataSprite = nullptr;
	vertexResourceSprite->Map(0, nullptr, reinterpret_cast<void**>(&vertexDataSprite));
	vertexDataSprite[0].position = { 0.0f,360.0f,0.0f,1.0f };
	vertexDataSprite[0].texcoord = { 0.0f,1.0f };
	vertexDataSprite[1].position = { 0.0f,0.0f,0.0f,1.0f };
	vertexDataSprite[1].texcoord = { 0.0f,0.0f };
	vertexDataSprite[2].position = { 640.0f,360.0f,0.0f,1.0f };
	vertexDataSprite[2].texcoord = { 1.0f,1.0f };

	vertexDataSprite[3].position = { 0.0f,0.0f,0.0f,1.0f };
	vertexDataSprite[3].texcoord = { 0.0f,0.0f };
	vertexDataSprite[4].position = { 640.0f,0.0f,0.0f,1.0f };
	vertexDataSprite[4].texcoord = { 1.0f,0.0f };
	vertexDataSprite[5].position = { 640.0f,360.0f,0.0f,1.0f };
	vertexDataSprite[5].texcoord = { 1.0f,1.0f };

	Microsoft::WRL::ComPtr<ID3D12Resource> transformationMatrixResourceSprite = CreateBufferResource(device, sizeof(ParticleForrGPU));
	ParticleForrGPU* transformationMatrixDataSprite = nullptr;
	transformationMatrixResourceSprite->Map(0, nullptr, reinterpret_cast<void**>(&transformationMatrixDataSprite));
	transformationMatrixDataSprite->WVP = MakeIdentity4x4();
	transformationMatrixDataSprite->world = MakeIdentity4x4();
	Transform transformSprite{ { 1.0f,1.0f,1.0f },{ 0.0f,0.0f,0.0f },{ 0.0f,0.0f,0.0f } };

	//uint32_t lonIndex = 0;
	//uint32_t latIndex = 0;

	//float u = float(lonIndex) / float(kSubdivision);
	//float v = 1.0f - float(latIndex) / float(kSubdivision);

	//const float kLonEvery = float(M_PI) * 2.0f / float(kSubdivision);
	//const float kLatEvery = float(M_PI) / float(kSubdivision);
	//for (latIndex = 0; latIndex < kSubdivision; ++latIndex) {
	//	float lat = -float(M_PI) / 2.0f + kLatEvery * latIndex;
	//	for (lonIndex = 0; lonIndex < kSubdivision; ++lonIndex) {
	//		uint32_t start = (latIndex * kSubdivision + lonIndex) * 6;
	//		float lon = lonIndex * kLonEvery;


	//		uint32_t startIndex = (latIndex * kSubdivision + lonIndex) * 6;
	//		float u = float(lonIndex) / float(kSubdivision);
	//		float v = 1.0f - float(latIndex) / float(kSubdivision);
	//		float uStep = 1.0f / float(kSubdivision);
	//		float vStep = 1.0f / float(kSubdivision);

	//		// a: 基準点 (lat, lon)
	//		vertexData[start].position.x = cos(lat) * cos(lon);
	//		vertexData[start].position.y = sin(lat);
	//		vertexData[start].position.z = cos(lat) * sin(lon);
	//		vertexData[start].position.w = 1.0f;
	//		vertexData[start].texcoord = { u, v };

	//		vertexData[start].normal.x = vertexData[start].position.x;
	//		vertexData[start].normal.y = vertexData[start].position.y;
	//		vertexData[start].normal.z = vertexData[start].position.z;

	//		// b: (lat + θd, lon)
	//		vertexData[start + 1].position.x = cos(lat + kLatEvery) * cos(lon);
	//		vertexData[start + 1].position.y = sin(lat + kLatEvery);
	//		vertexData[start + 1].position.z = cos(lat + kLatEvery) * sin(lon);
	//		vertexData[start + 1].position.w = 1.0f;
	//		vertexData[start + 1].texcoord = { u, v - vStep };

	//		vertexData[start + 1].normal.x = vertexData[start + 1].position.x;
	//		vertexData[start + 1].normal.y = vertexData[start + 1].position.y;
	//		vertexData[start + 1].normal.z = vertexData[start + 1].position.z;

	//		// c: (lat, lon + φd)
	//		vertexData[start + 2].position.x = cos(lat) * cos(lon + kLonEvery);
	//		vertexData[start + 2].position.y = sin(lat);
	//		vertexData[start + 2].position.z = cos(lat) * sin(lon + kLonEvery);
	//		vertexData[start + 2].position.w = 1.0f;
	//		vertexData[start + 2].texcoord = { u + uStep, v };

	//		vertexData[start + 2].normal.x = vertexData[start + 2].position.x;
	//		vertexData[start + 2].normal.y = vertexData[start + 2].position.y;
	//		vertexData[start + 2].normal.z = vertexData[start + 2].position.z;

	//		// c (2つ目の三角形の開始点として再利用)
	//		vertexData[start + 3] = vertexData[start + 2];

	//		vertexData[start + 3].normal.x = vertexData[start + 3].position.x;
	//		vertexData[start + 3].normal.y = vertexData[start + 3].position.y;
	//		vertexData[start + 3].normal.z = vertexData[start + 3].position.z;

	//		// b (2つ目の三角形の開始点として再利用)
	//		vertexData[start + 4] = vertexData[start + 1];

	//		vertexData[start + 4].normal.x = vertexData[start + 4].position.x;
	//		vertexData[start + 4].normal.y = vertexData[start + 4].position.y;
	//		vertexData[start + 4].normal.z = vertexData[start + 4].position.z;

	//		// d: (lat + θd, lon + φd)
	//		vertexData[start + 5].position.x = cos(lat + kLatEvery) * cos(lon + kLonEvery);
	//		vertexData[start + 5].position.y = sin(lat + kLatEvery);
	//		vertexData[start + 5].position.z = cos(lat + kLatEvery) * sin(lon + kLonEvery);
	//		vertexData[start + 5].position.w = 1.0f;
	//		vertexData[start + 5].texcoord = { u + uStep, v - vStep };

	//		vertexData[start + 5].normal.x = vertexData[start + 5].position.x;
	//		vertexData[start + 5].normal.y = vertexData[start + 5].position.y;
	//		vertexData[start + 5].normal.z = vertexData[start + 5].position.z;

	//	}
	//}



	bool useBillboard = true;
	int cameraViewMode = 1;
	bool useMonsterBall = true;
	bool isParticleUpdate = true;
	bool isParticleSpawn = false;

	bool isFireActive = false;
	Vector3 fireCenter = { 0.0f,0.0f,0.0f };
	float fireRadius = 0.2f;
	float fireSpreadSpeed = 0.8f;
	float fireMaxRadius = 6.0f;

	Vector3 explosionCenter = { 0.0f, 1.0f, 0.0f };
	float explosionFlash = 0.0f;
	float lightBaseIntensity = 1.0f;

	Microsoft::WRL::ComPtr<ID3D12Resource> materialResourceParticle = CreateBufferResource(device, sizeof(Material));
	Material* materialDataParticle = nullptr;
	materialResourceParticle->Map(0, nullptr, reinterpret_cast<void**>(&materialDataParticle));
	materialDataParticle->color = { 1.0f, 1.0f, 1.0f, 1.0f };
	materialDataParticle->enableLighting = false;
	materialDataParticle->uvTransform = MakeIdentity4x4();

	Microsoft::WRL::ComPtr<ID3D12Resource>  materialResourceSprite = CreateBufferResource(device, sizeof(Material));
	Material* materialDataSprite = nullptr;
	materialResourceSprite->Map(0, nullptr, reinterpret_cast<void**>(&materialDataSprite));
	materialDataSprite->color = { 1.0f, 1.0f, 1.0f, 1.0f };
	materialDataSprite->enableLighting = false;
	materialDataSprite->uvTransform = MakeIdentity4x4();

	Microsoft::WRL::ComPtr<ID3D12Resource>  indexResourceSprite = CreateBufferResource(device, sizeof(uint32_t) * 6);
	D3D12_INDEX_BUFFER_VIEW indexBufferViewSprite{};
	//リソースの先頭のアドレスから使う
	indexBufferViewSprite.BufferLocation = indexResourceSprite->GetGPUVirtualAddress();
	//使用するリソースのサイズはインデックス６つ分のサイズ
	indexBufferViewSprite.SizeInBytes = sizeof(uint32_t) * 6;
	//インデックスはuint32_tとする
	indexBufferViewSprite.Format = DXGI_FORMAT_R32_UINT;
	//インデックスリソースにデータを書き込む
	uint32_t* indexDataSprite = nullptr;
	indexResourceSprite->Map(0, nullptr, reinterpret_cast<void**>(&indexDataSprite));
	indexDataSprite[0] = 0; indexDataSprite[1] = 1; indexDataSprite[2] = 2;
	indexDataSprite[3] = 1; indexDataSprite[4] = 3; indexDataSprite[5] = 2;

	Microsoft::WRL::ComPtr<IXAudio2> xAudio2;
	IXAudio2MasteringVoice* masterVoice;
	//XAoudioエンジンのインスタンスを生成
	hr = XAudio2Create(&xAudio2, 0, XAUDIO2_DEFAULT_PROCESSOR);
	hr = xAudio2->CreateMasteringVoice(&masterVoice);

	SoundPlayWave(xAudio2.Get(), soundData1);



	const uint32_t kNumInstance = 1024;

	Microsoft::WRL::ComPtr<ID3D12Resource> instancingResource = CreateBufferResource(device, sizeof(ParticleForrGPU) * kNumInstance);
	ParticleForrGPU* instancingData = nullptr;
	instancingResource->Map(0, nullptr, reinterpret_cast<void**>(&instancingData));
	for (uint32_t index = 0; index < kNumInstance; ++index) {
		instancingData[index].WVP = MakeIdentity4x4();
		instancingData[index].world = MakeIdentity4x4();
		instancingData[index].color = Vector4(1.0f, 1.0f, 1.0f, 1.0f);
	}

	D3D12_SHADER_RESOURCE_VIEW_DESC instancingSrvDesc{};
	instancingSrvDesc.Format = DXGI_FORMAT_UNKNOWN;
	instancingSrvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	instancingSrvDesc.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
	instancingSrvDesc.Buffer.FirstElement = 0;
	instancingSrvDesc.Buffer.Flags = D3D12_BUFFER_SRV_FLAG_NONE;
	instancingSrvDesc.Buffer.NumElements = kNumInstance;
	instancingSrvDesc.Buffer.StructureByteStride = sizeof(ParticleForrGPU);
	D3D12_CPU_DESCRIPTOR_HANDLE instancingSrvHandleCPU = GetCPUDescriptorHandle(srvDescriptorHeap, descriptorSizeSRV, 3);
	D3D12_GPU_DESCRIPTOR_HANDLE instancingSrvHandleGPU = GetGPUDescriptorHandle(srvDescriptorHeap, descriptorSizeSRV, 3);
	device->CreateShaderResourceView(instancingResource.Get(), &instancingSrvDesc, instancingSrvHandleCPU);

	std::random_device seedGenerator;
	std::mt19937 randomEngine(seedGenerator());

	std::list<Particle>particle;
	particle.push_back(MakeNewParticle(randomEngine, Vector3{ 0.0f, 0.0f, 0.0f }));
	particle.push_back(MakeNewParticle(randomEngine, Vector3{ 0.0f, 0.0f, 0.0f }));
	particle.push_back(MakeNewParticle(randomEngine, Vector3{ 0.0f, 0.0f, 0.0f }));

	DebugCamera debugCamera;
	debugCamera.Initialize();
	bool isDubugCameraActive = false;

	Emitter emitter{};
	emitter.count = 3;
	emitter.frequency = 0.5f;
	emitter.frequencyTime = 0.0f;

	AccelerationField accelerationField;
	accelerationField.acceleration = { 15.0f,0.0f,0.0f };
	accelerationField.area.min = { -1.0f,-1.0f,-1.0f };
	accelerationField.area.max = { 1.0f,1.0f,1.0f };

	// 後: バッファを作って Map し、そこに値を書く
	Microsoft::WRL::ComPtr<ID3D12Resource> spotLightResource = CreateBufferResource(device, sizeof(SpotLight));
	SpotLight* spotLightData = nullptr;
	spotLightResource->Map(0, nullptr, reinterpret_cast<void**>(&spotLightData));
	spotLightData->color = { 1.0f,1.0f,1.0f,1.0f };
	spotLightData->position = { 2.0f,1.25f,0.0f };
	spotLightData->distance = 7.0f;
	spotLightData->direction = Normalize({ -1.0f,-1.0f,0.0f });
	spotLightData->intensity = 4.0f;
	spotLightData->decay = 2.0f;
	spotLightData->cosAngle = std::cos(std::numbers::pi_v<float> / 3.0f);





	// windowの×ボタンが押されるまでループ
	while (true) {
		if (winApp->processMessage()) {
			break;
		}
		else {
			input->Update();

			if (input->PushKey(DIK_0)) {
				OutputDebugStringA("Hit 0\n");
			}

#ifdef USE_IMGUI
			ImGui_ImplDX12_NewFrame();
			ImGui_ImplWin32_NewFrame();
			ImGui::NewFrame();
			// ===== デバッグUI（1ウィンドウに集約）=====
			ImGui::SetNextWindowPos(ImVec2(10.0f, 10.0f), ImGuiCond_FirstUseEver);
			ImGui::SetNextWindowSize(ImVec2(400.0f, 560.0f), ImGuiCond_FirstUseEver);
			ImGui::Begin("Debug");

			// α値のバー付きカラーピッカー用フラグ
			const ImGuiColorEditFlags colorFlags = ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf;


			// ライティング・スペキュラ共通UI
			const char* specularTypeNames[] = { "kSpecularTypePhong", "kSpecularTypeBlinnPhong" };
			auto lightingUI = [&](Material* material) {
				bool enableLighting = material->enableLighting != 0;
				if (ImGui::Checkbox("enableLighting", &enableLighting)) {
					material->enableLighting = enableLighting ? 1 : 0;
				}
				ImGui::Combo("SpecularType", &material->specularType, specularTypeNames, kCountOfSpecularType);
				ImGui::DragFloat("Shininess", &material->shininess, 0.1f, 1.0f, 256.0f);
				};
			const char* blendModeNames[] = {
				"kBlendModeNone", "kBlendModeNomral", "kBlendModeAdd",
				"kBlendModeSubtract", "kBlendModeMultiply", "kBlendModeScreen" };

			if (ImGui::CollapsingHeader("Model (plane.obj)", ImGuiTreeNodeFlags_DefaultOpen)) {
				ImGui::PushID("model");
				ImGui::Checkbox("useMonsterBall", &useMonsterBall);
				ImGui::ColorEdit4("Material Color (RGBA)", &materialData->color.x, colorFlags);
				ImGui::DragFloat3("scale", &transform.scale.x, 0.01f);
				ImGui::DragFloat3("rotate", &transform.rotate.x, 0.01f);
				ImGui::DragFloat3("translate", &transform.translate.x, 0.01f);
				ImGui::PopID();
			}

			if (ImGui::CollapsingHeader("Sphere", ImGuiTreeNodeFlags_DefaultOpen)) {
				ImGui::PushID("sphere");
				ImGui::ColorEdit4("Material Color (RGBA)", &materialDataSphere->color.x, colorFlags);
				ImGui::DragFloat3("scale", &transformSphere.scale.x, 0.01f);
				ImGui::DragFloat3("rotate", &transformSphere.rotate.x, 0.01f);
				ImGui::DragFloat3("translate", &transformSphere.translate.x, 0.01f);
				ImGui::PopID();
			}

			if (ImGui::CollapsingHeader("Camera", ImGuiTreeNodeFlags_DefaultOpen)) {
				ImGui::PushID("camera");
				ImGui::DragFloat3("rotate", &cameraTransform.rotate.x, 0.01f);
				ImGui::DragFloat3("translate", &cameraTransform.translate.x, 0.01f);
				ImGui::PopID();
			}

			if (ImGui::CollapsingHeader("Particle", ImGuiTreeNodeFlags_DefaultOpen)) {
				ImGui::PushID("particle");
				ImGui::Checkbox("Update (move)", &isParticleUpdate);
				ImGui::Checkbox("Spawn", &isParticleSpawn);

				if (ImGui::RadioButton("Front", &cameraViewMode, 0)) {
					cameraTransform.rotate = { 0.0f, 0.0f, 0.0f };
					cameraTransform.translate = { 0.0f, 0.0f, -15.0f };
				}
				ImGui::SameLine();
				if (ImGui::RadioButton("TopDown", &cameraViewMode, 1)) {
					cameraTransform.rotate = { std::numbers::pi_v<float> / 3.0f, 0.0f, 0.0f };
					cameraTransform.translate = { 0.0f, 23.0f, -10.0f };
				}

				if (ImGui::Button("Add Particle")) {
					particle.splice(particle.end(), Emit(emitter, randomEngine));
				}

				if (ImGui::Button("Ignite")) { isFireActive = true; fireRadius = 0.2f; }
				ImGui::SameLine();
				if (ImGui::Button("Extinguish")) { isFireActive = false; }
				ImGui::DragFloat3("FireCenter", &fireCenter.x, 0.05f);
				ImGui::DragFloat("SpreadSpeed", &fireSpreadSpeed, 0.01f, 0.0f, 5.0f);
				ImGui::DragFloat("MaxRadius", &fireMaxRadius, 0.05f, 0.5f, 20.0f);

				if (ImGui::Button("Explode")) {
					if (explosionFlash <= 0.0f) {
						lightBaseIntensity = directionalLightData->intensity;
					}
					MakeExplosion(randomEngine, explosionCenter, particle);
					explosionFlash = 1.0f;
				}
				ImGui::DragFloat3("ExplosionCenter", &explosionCenter.x, 0.05f);

				ImGui::DragFloat3("EmitterTranslate", &emitter.transform.translate.x, 0.01f, -100.0f, 100.0f);
				ImGui::PopID();
			}

			if (ImGui::CollapsingHeader("Sprite", ImGuiTreeNodeFlags_DefaultOpen)) {
				ImGui::PushID("sprite");
				ImGui::ColorEdit4("Material Color (RGBA)", &materialDataSprite->color.x, colorFlags);
				ImGui::DragFloat3("scale", &transformSprite.scale.x, 0.01f);
				ImGui::DragFloat3("rotate", &transformSprite.rotate.x, 0.01f);
				ImGui::DragFloat3("translate", &transformSprite.translate.x, 1.0f);
				ImGui::SeparatorText("UV Transform");
				ImGui::DragFloat2("UVTranslate", &uvTransformSprite.translate.x, 0.01f, -10.0f, 10.0f);
				ImGui::DragFloat2("UVScale", &uvTransformSprite.scale.x, 0.01f, -10.0f, 10.0f);
				ImGui::SliderAngle("UVRotate", &uvTransformSprite.rotate.z);
				ImGui::PopID();
			}

			if (ImGui::CollapsingHeader("Point Light")) {
				ImGui::PushID("pointLight");
				ImGui::DragFloat3("position", &pointLightData->position.x, 0.05f);
				ImGui::DragFloat("intensity", &pointLightData->intensity, 0.01f);
				ImGui::ColorEdit4("color", &pointLightData->color.x, colorFlags);
				ImGui::PopID();
			}

			if (ImGui::CollapsingHeader("Spot Light")) {
				ImGui::PushID("spotLight");
				static float spotAngle = std::numbers::pi_v<float> / 3.0f;
				ImGui::ColorEdit4("color", &spotLightData->color.x, colorFlags);
				ImGui::DragFloat3("position", &spotLightData->position.x, 0.05f);
				if (ImGui::DragFloat3("direction", &spotLightData->direction.x, 0.01f)) {
					spotLightData->direction = Normalize(spotLightData->direction);
				}
				ImGui::DragFloat("intensity", &spotLightData->intensity, 0.01f, 0.0f, 100.0f);
				ImGui::DragFloat("distance", &spotLightData->distance, 0.05f, 0.1f, 100.0f);
				ImGui::DragFloat("decay", &spotLightData->decay, 0.01f, 0.0f, 10.0f);
				if (ImGui::SliderAngle("angle", &spotAngle, 1.0f, 89.0f)) {
					spotLightData->cosAngle = std::cos(spotAngle);
				}
				ImGui::PopID();
			}

			if (ImGui::CollapsingHeader("Terrain")) {
				ImGui::PushID("terrain");
				ImGui::DragFloat3("translate", &transform2.translate.x, 0.05f);
				ImGui::DragFloat3("scale", &transform2.scale.x, 0.01f);
				ImGui::PopID();
			}

			if (ImGui::CollapsingHeader("Directional Light")) {
				ImGui::PushID("light");
				ImGui::ColorEdit4("color", &directionalLightData->color.x, colorFlags);
				ImGui::DragFloat3("direction", &directionalLightData->direction.x, 0.01f);
				ImGui::DragFloat("intensity", &directionalLightData->intensity, 0.01f);
				ImGui::PopID();
			}

			ImGui::Separator();
			static bool showDemoWindow = false;
			ImGui::Checkbox("Show ImGui Demo", &showDemoWindow);
			ImGui::End();

			if (showDemoWindow) {
				ImGui::ShowDemoWindow(&showDemoWindow);
			}



			ImGui::Render();
#endif



			//--- ここに毎フレームの更新処理を記述する ---			
			// カメラ行列からビュー行列を更新（デバッグカメラ中は除く）
			if (!isDubugCameraActive) {
				cameraMatrix = MakeAffineMatrix(cameraTransform.scale, cameraTransform.rotate, cameraTransform.translate);
				viewMatrix = Inverse(cameraMatrix);
				cameraData->worldPosition = cameraTransform.translate;
			}

			Matrix4x4 worldMatrixSprite = MakeAffineMatrix(transformSprite.scale, transformSprite.rotate, transformSprite.translate);
			Matrix4x4 viewMatrixSprite = MakeIdentity4x4();
			Matrix4x4 projectionMatrixSprite = MakeOrthographicMatrix(0.0f, 0.0f, float(WinApp::kClientWidth), float(WinApp::kClientHeight), 0.0f, 100.0f);
			Matrix4x4 worldViewProjectionMatrixSprite = Multiply(worldMatrixSprite, Multiply(viewMatrixSprite, projectionMatrixSprite));
			transformationMatrixDataSprite->WVP = worldViewProjectionMatrixSprite;
			transformationMatrixDataSprite->world = worldMatrixSprite;

			//transform.rotate.y += 0.03f;
			Matrix4x4 worldMatrix = MakeAffineMatrix(transform.scale, transform.rotate, transform.translate);
			projectionMatrix = MakePerspectiveFovMatrix(0.45f, static_cast<float>(WinApp::kClientWidth) / WinApp::kClientHeight, 0.1f, 100.0f);
			// 2. WVP行列の合成と定数バッファへの転送
			Matrix4x4 worldViewProjectionMatrix = Multiply(worldMatrix, Multiply(viewMatrix, projectionMatrix));
			wvpData->WVP = worldViewProjectionMatrix;
			wvpData->World = worldMatrix;

			// viewMatrix・projectionMatrixはモデルと共通のカメラを使う
			Matrix4x4 worldMatrixSphere = MakeAffineMatrix(transformSphere.scale, transformSphere.rotate, transformSphere.translate);
			Matrix4x4 worldViewProjectionMatrixSphere = Multiply(worldMatrixSphere, Multiply(viewMatrix, projectionMatrix));
			wvpDataSphere->WVP = worldViewProjectionMatrixSphere;
			wvpDataSphere->World = worldMatrixSphere;

			//terrain
			Matrix4x4 worldMatrix2 = MakeAffineMatrix(transform2.scale, transform2.rotate, transform2.translate);
			wvpData2->WVP = Multiply(worldMatrix2, Multiply(viewMatrix, projectionMatrix));
			wvpData2->World = worldMatrix2;
			wvpData2->WorldInverseTranspose = Transpose(Inverse(worldMatrix2));

			Matrix4x4 uvTransformMatrix = MakeScaleMatrix(uvTransformSprite.scale);
			uvTransformMatrix = Multiply(uvTransformMatrix, MakeRotateZMatrix(uvTransformSprite.rotate.z));
			uvTransformMatrix = Multiply(uvTransformMatrix, MakeTranslationMatrix(uvTransformSprite.translate));
			materialDataSprite->uvTransform = uvTransformMatrix;
			cameraData->worldPosition = debugCamera.translation_;

			if (input->PushKey(DIK_SPACE)) {
				isDubugCameraActive = !isDubugCameraActive;
			}

			if (isDubugCameraActive) {
				debugCamera.Update();
				viewMatrix = debugCamera.viewMatrix_;
			}

			//ビュー行列とプロジェクション行列を合成
			Matrix4x4 viewProjectionMatrix = Multiply(viewMatrix, projectionMatrix);

			Matrix4x4 billboardMatrix = MakeIdentity4x4();
			if (useBillboard) {
				Matrix4x4 backToFrontMatrix = MakeRotateYMatrix(std::numbers::pi_v<float>);
				Matrix4x4 camMatrix = Inverse(viewMatrix);
				billboardMatrix = Multiply(backToFrontMatrix, camMatrix);
				billboardMatrix.m[3][0] = 0.0f;
				billboardMatrix.m[3][1] = 0.0f;
				billboardMatrix.m[3][2] = 0.0f;
			}

			// 生成
			if (isParticleSpawn) {
				for (std::list<Particle>::iterator particleIterator = particle.begin();
					particleIterator != particle.end();) {
					if ((*particleIterator).lifeTime <= (*particleIterator).currentTime) {
						particleIterator = particle.erase(particleIterator);
						continue;
					}
					++particleIterator;


				}
				isParticleSpawn = false;
			}

			uint32_t numInstance = 0;
			const float kDeltaTime = 1.0f / 60.0f;

			if (isFireActive) {
				fireRadius = (std::min)(fireRadius + fireSpreadSpeed * kDeltaTime, fireMaxRadius);
				uint32_t fireCount = (uint32_t)(std::min)(2.0f + fireRadius * 3.0f, 10.0f);
				for (uint32_t i = 0; i < fireCount; ++i) {
					particle.push_back(MakeFireParticle(randomEngine, fireCenter, fireRadius));
				}
			}

			// 移動
			for (std::list<Particle>::iterator it = particle.begin(); it != particle.end();) {
				// 寿命が尽きたら削除
				if (it->lifeTime <= it->currentTime) {
					it = particle.erase(it);
					continue;
				}

				// GPUバッファの上限を超えないようにする
				if (numInstance >= kNumInstance) {
					break;
				}

				if (isParticleUpdate) {
					if (IsCollision(accelerationField.area, it->transform.translate)) {
						it->velocity.x += accelerationField.acceleration.x * kDeltaTime;
						it->velocity.y += accelerationField.acceleration.y * kDeltaTime;
						it->velocity.z += accelerationField.acceleration.z * kDeltaTime;
					}
					UpdateBlastVelocity(*it, kDeltaTime);
					it->transform.translate.x += it->velocity.x * kDeltaTime;
					it->transform.translate.y += it->velocity.y * kDeltaTime;
					it->transform.translate.z += it->velocity.z * kDeltaTime;
					it->currentTime += kDeltaTime;
				}

				float t = it->currentTime / it->lifeTime;
				float alpha = 1.0f - t;

				Vector3 drawScale = it->transform.scale;
				if (it->isFire) {
					float s = 1.0f - 0.6f * t;
					drawScale = { drawScale.x * s, drawScale.y * s, drawScale.z * s };
				}

				Vector4 blastColor = {};
				if (it->blast != kBlastNone) {
					ApplyBlastLook(*it, t, drawScale, blastColor, alpha);
				}

				Matrix4x4 particleWorldMatrix = Multiply(
					Multiply(MakeScaleMatrix(drawScale), billboardMatrix),
					MakeTranslationMatrix(it->transform.translate));
				Matrix4x4 wvp = Multiply(particleWorldMatrix, viewProjectionMatrix);

				instancingData[numInstance].WVP = wvp;
				instancingData[numInstance].world = particleWorldMatrix;
				instancingData[numInstance].color = it->isFire ? FireColor(t) : it->color;
				if (it->blast != kBlastNone) {
					instancingData[numInstance].color = blastColor;
				}
				instancingData[numInstance].color.w = alpha;
				++numInstance;
				++it;
			}

			if (explosionFlash > 0.0f) {
				explosionFlash = (std::max)(0.0f, explosionFlash - kDeltaTime * 3.0f);
				directionalLightData->intensity = lightBaseIntensity + explosionFlash * 3.0f;
				directionalLightData->color = { 1.0f, 0.6f + 0.4f * (1.0f - explosionFlash), 0.3f + 0.7f * (1.0f - explosionFlash), 1.0f };
				if (explosionFlash == 0.0f) {
					directionalLightData->intensity = lightBaseIntensity;
					directionalLightData->color = { 1.0f, 1.0f, 1.0f, 1.0f };
				}
			}

			emitter.frequencyTime += kDeltaTime;
			if (emitter.frequency <= emitter.frequencyTime) {
				particle.splice(particle.end(), Emit(emitter, randomEngine));
				emitter.frequencyTime -= emitter.frequency;
			}




			// --- ここに毎フレームの描画処理を記述する ---

			dxCommon->PreDraw();
			commandList->SetGraphicsRootSignature(rootSignature.Get());
			commandList->SetPipelineState(graphicsPipelineState.Get());
			commandList->SetGraphicsRootConstantBufferView(4, cameraResource->GetGPUVirtualAddress());
			commandList->SetGraphicsRootConstantBufferView(5, pointLightResource->GetGPUVirtualAddress());
			commandList->SetGraphicsRootConstantBufferView(6, spotLightResource->GetGPUVirtualAddress());

			commandList->IASetVertexBuffers(0, 1, &vertexBufferView);
			commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);



			commandList->SetGraphicsRootConstantBufferView(0, materialResource->GetGPUVirtualAddress());
			commandList->SetGraphicsRootConstantBufferView(1, wvpResource->GetGPUVirtualAddress());
			commandList->SetGraphicsRootConstantBufferView(3, directionalLightResource->GetGPUVirtualAddress());
			commandList->IASetIndexBuffer(&indexBufferViewSprite);
			commandList->SetGraphicsRootDescriptorTable(2, useMonsterBall ? textureSrvHandleGPU2 : textureSrvHandleGPU);
			commandList->DrawInstanced(UINT(modelData.vertices.size()), 1, 0, 0);

			commandList->SetGraphicsRootConstantBufferView(0, materialResourceSphere->GetGPUVirtualAddress());
			commandList->SetGraphicsRootConstantBufferView(1, wvpResourceSphere->GetGPUVirtualAddress());
			commandList->SetGraphicsRootDescriptorTable(2, textureSrvHandleGPU);
			commandList->IASetVertexBuffers(0, 1, &vertexBufferViewSphere);
			commandList->DrawInstanced(vertexCount, 1, 0, 0);

			commandList->SetGraphicsRootConstantBufferView(0, materialResourceSprite->GetGPUVirtualAddress());
			commandList->SetGraphicsRootDescriptorTable(2, textureSrvHandleGPU);
			commandList->IASetVertexBuffers(0, 1, &vertexBufferViewSprite);
			commandList->SetGraphicsRootConstantBufferView(1, transformationMatrixResourceSprite->GetGPUVirtualAddress());
			commandList->DrawInstanced(6, 1, 0, 0);
			commandList->DrawIndexedInstanced(6, 1, 0, 0, 0);

			//terrain
			commandList->SetGraphicsRootConstantBufferView(0, materialResource2->GetGPUVirtualAddress());
			commandList->SetGraphicsRootConstantBufferView(1, wvpResource2->GetGPUVirtualAddress());
			commandList->SetGraphicsRootDescriptorTable(2, textureSrvHandleGPU3);
			commandList->IASetVertexBuffers(0, 1, &vertexBufferView2);
			commandList->DrawInstanced(UINT(modelData2.vertices.size()), 1, 0, 0);

			//particle
			commandList->SetGraphicsRootSignature(particleRootSignature.Get());
			commandList->SetPipelineState(particlePipelineState.Get());
			commandList->IASetVertexBuffers(0, 1, &vertexBufferView);
			commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

			commandList->SetGraphicsRootConstantBufferView(0, materialResourceParticle->GetGPUVirtualAddress());
			commandList->SetGraphicsRootDescriptorTable(1, instancingSrvHandleGPU);
			commandList->SetGraphicsRootDescriptorTable(2, textureSrvHandleGPUParticle);
			commandList->SetGraphicsRootConstantBufferView(3, directionalLightResource->GetGPUVirtualAddress());



			if (numInstance > 0) {
				commandList->DrawInstanced(UINT(modelData.vertices.size()), numInstance, 0, 0);
			}





#ifdef USE_IMGUI
			ImGui_ImplDX12_RenderDrawData(ImGui::GetDrawData(), commandList);
#endif
			dxCommon->PostDraw();
		}
	}

#ifdef USE_IMGUI
	ImGui_ImplDX12_Shutdown();
	ImGui_ImplWin32_Shutdown();
	ImGui::DestroyContext();
#endif

	winApp->Finalize();

	delete dxCommon;
	dxCommon = nullptr;

	DestroyWindow(hwnd);
	delete winApp;
	winApp = nullptr;
	delete input;
	input = nullptr;


	return 0;
}