#pragma once
#include <d3d12.h>
#include <wrl.h>
#include <cstdint>

#include "MyMath.h"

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

struct TransformationMatrix {
	Matrix4x4 WVP;
	Matrix4x4 World;
	Matrix4x4 WorldInverseTranspose;
};

class SpriteCommon;
class Sprite {
public:
	void Initialize(SpriteCommon* spriteCommon);
	void Update();
	void Draw();
private:
	SpriteCommon* spriteCommon_ = nullptr;

	void CreateVertexData();
	void CreateMaterialData();
	void CreateTransformationData();
	// バッファリソース
	Microsoft::WRL::ComPtr<ID3D12Resource> vertexResource;
	Microsoft::WRL::ComPtr<ID3D12Resource> indexResource;
	Microsoft::WRL::ComPtr<ID3D12Resource> materialResource;
	Microsoft::WRL::ComPtr<ID3D12Resource> transformationMatrixResource;
	// バッファリソース内のデータを示すポインタ
	VertexData* vertexData = nullptr;
	uint32_t* indexData = nullptr;
	Material* materialData = nullptr;
	TransformationMatrix* transformationMatrixData = nullptr;
	// バッファリソースの使い道を補足するバッファビュー
	D3D12_VERTEX_BUFFER_VIEW vertexBufferView{};
	D3D12_INDEX_BUFFER_VIEW indexBufferView{};
};