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
	void Initialize(SpriteCommon* spriteCommon,uint32_t textureIndex=UINT32_MAX);
	void Update();
	void Draw();

	Vector2 position = { 0.0f,0.0f };
	//getter
	const Vector2& GetPosition()const { return position; }
	
	//setter
	void SetPosition(const Vector2& position) { this->position = position; }
	
	//回転
	float GetRotation() const { return rotation; }
	void SetRotation(float rotation) { this->rotation = rotation; }
	
	//色
	const Vector4& GetColor()const { return materialData->color; }
	void SetColor(const Vector4& color) { materialData->color = color; }
	
	//サイズ	
	const Vector2& GetSize()const { return size; }
	void SetSize(const Vector2& size) { this->size = size; }
	
	//setter
	void SetAnchorPoint(const Vector2& anchorPoint) { this->anchorPoint = anchorPoint; }
	void SetIsFlipX(bool isFlipX) { isFlipX_ = isFlipX; }
	void SetIsFlipY(bool isFlipY) { isFlipY_ = isFlipY; }
	
	//テクスチャ指定範囲setter
	void SetTextureLeftTop(const Vector2& textureLeftTop) { this->textureLeftTop = textureLeftTop; }
	void SetTextureSize(const Vector2& textureSize) { this->textureSize = textureSize; }
	
	//テクスチャ番号 getter
	uint32_t GetTextureIndex()const { return textureIndex; }

	//getter
	const Vector2& GetAnchorPoint() const { return anchorPoint; }
	bool GetIsFlipX() const { return isFlipX_; }
	bool GetIsFlipY() const { return isFlipY_; }
	
	//テクスチャ指定範囲getter
	const Vector2& GetTextureKeftTop()const { return textureLeftTop; }
	const Vector2& GetTextureSize()const { return textureSize; }

	//テクスチャ番号　setter
	void SetTextureIndex(uint32_t textureIndex) { this->textureIndex = textureIndex; }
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

	float rotation = 0.0f;
	Vector2 size = { 640.0f,360.0f };
	Vector2 anchorPoint = { 0.0f,0.0f };
	//左右フリップ
	bool isFlipX_ = false;
	//上下フリップ
	bool isFlipY_ = false;
	//テクスチャ左上座標
	Vector2 textureLeftTop = { 0.0f,0.0f };
	//テクスチャ切り出しサイズ
	Vector2 textureSize = { 100.0f,100.0f };	
	//テクスチャ番号
	uint32_t textureIndex = 0;
	//テクスチャサイズをイメージに合わせる
	void AdjustTextureSize();

	
};