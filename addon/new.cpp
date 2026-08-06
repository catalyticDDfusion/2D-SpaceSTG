#include <iostream>
#include <cmath>
#include <iomanip>
#include <algorithm>
#include <cstdio>
#include <vector>

using namespace std;

//  魔法常数
constexpr double PI = 3.14159265358979323846;
constexpr double K  = 0.10;   // 基准情景反算标定
constexpr double MU = 0.42;   // 强度主导区指数 (金属 0.40~0.45)
// 材料属性

struct material {
    double density;
    double hardness;
    double brittleness; // 脆度 (控制碎片尺寸)
    double Rmax = 0.2;  // 最大崩落比 (控制崩落厚度占比)
    double soundSpeed;
    double SF = 0.60;   // depth/radius 形状因子 (浅碟形)
    double eVapor = 0.0; // 蒸发能 (J/kg)
};

struct armorBlock {
        double thicknessM;
        bool destroyed;
        int blockIndex;
};

// 冲击输入参数
struct impactInput {
        double impactPosX;
        double impactVelocity;
        double projectileLength;
        double projectileRadius;
        double angleOfImpact;
        material projectileMaterial;
};
// 挖坑参数
struct craterParameters {
        double depth;
        double radius;
};
// 崩落参数
struct spallParameters {
        double mass = 0.0;// 平均质量
        double velocity = 0.0;// 平均速度
        int count = 0;// 数量
        double angle = 0.0;// 喷射角度
        double radius = 0.0;// 崩落半径
        double thickness = 0.0;// 崩落厚度
};

struct fragPara {
        double mass;
        double velocity;
        double angleF;
        double angleR;
        int count[2]={0, 0}; // 前向/后向碎片数量
        double exitLength;   // 弹丸出射长度
};

struct plsmaPara{
        double PlsmaImpulse; // 等离子冲量
        double PlsmaEnergy;  // 等离子能量
};


struct expelParameters {
        fragPara fragments;
        plsmaPara plasma;
};
// 返回的冲击结果
struct impactResult {
        bool penetrated;
        craterParameters crater;
        spallParameters spall;
        expelParameters expel;

};

class armorPlate {
    private:
        double plateThicknessM;
        material mat;
        double blockWidthM;
        double plateWidthM;
        int blockCount;  // 甲块数量
        std::vector<armorBlock> blocks;  // 动态数组，尺寸由构造函数决定
    public:
        // 构造函数：根据甲片尺寸计算甲块数量并初始化数组，并初始化甲块厚度
        armorPlate(double thickness, const material& m, double blockW, double plateW)
            : plateThicknessM(thickness),
              mat(m),
              blockWidthM(blockW),
              plateWidthM(plateW),
              blockCount(static_cast<int>(std::ceil(plateW / blockW))),
              blocks(static_cast<size_t>(blockCount)) // 向上取整
        {
            // 初始化甲块厚度
            for (auto& block : blocks) {
                block.thicknessM = plateThicknessM;
                block.destroyed = false;
            }
        }
        //辅助函数
        //查询某长度处甲块厚度
        double getBlockThickness(double x) const {
            int index = static_cast<int>(std::floor((x + plateWidthM / 2.0) / blockWidthM));
            if (index < 0 || index >= blockCount) {
                return 0.0; // 超出范围返回0
            }
            return blocks[static_cast<size_t>(index)].thicknessM;
        }
        // 按照挖坑参数给甲块挖坑
        void applyCrater(const craterParameters& crater, double hitX) {
            double local = hitX + plateWidthM / 2.0;
            double bound = crater.radius + blockWidthM;

            int i0 = std::clamp(
                static_cast<int>(std::floor((local - bound) / blockWidthM)),
                0, blockCount - 1);
            int i1 = std::clamp(
                static_cast<int>(std::floor((local + bound) / blockWidthM)),
                0, blockCount - 1);

            for (int i = i0; i <= i1; ++i) {
                // 甲块区间 [left, right], 取块内距撞击点最近处 (坑最深)
                double left  = i * blockWidthM;
                double right = left + blockWidthM;
                double dist;
                if (local < left)       dist = left - local;
                else if (local > right) dist = local - right;
                else                    dist = 0.0;
                if (dist > crater.radius) continue;

                double removal = crater.depth * (1.0 - dist * dist / (crater.radius * crater.radius));
                if (removal <= 0.0) continue;

                armorBlock& blk = blocks[static_cast<size_t>(i)];
                blk.thicknessM -= removal;
                if (blk.thicknessM <= 0.0) {
                    blk.thicknessM = 0.0;
                    blk.destroyed = true;
                }
            }
        }
        // 背板崩落切除: 平底, 在崩落半径内均匀移除崩落厚度
        void applySpall(const spallParameters& spall, double hitX) {
            if (spall.thickness <= 0.0 || spall.radius <= 0.0) return;

            double local = hitX + plateWidthM / 2.0;
            double bound = spall.radius + blockWidthM;

            int i0 = std::clamp(
                static_cast<int>(std::floor((local - bound) / blockWidthM)),
                0, blockCount - 1);
            int i1 = std::clamp(
                static_cast<int>(std::floor((local + bound) / blockWidthM)),
                0, blockCount - 1);

            for (int i = i0; i <= i1; ++i) {
                double left  = i * blockWidthM;
                double right = left + blockWidthM;
                double dist;
                if (local < left)       dist = left - local;
                else if (local > right) dist = local - right;
                else                    dist = 0.0;
                if (dist > spall.radius) continue;

                armorBlock& blk = blocks[static_cast<size_t>(i)];
                double cut = (blk.thicknessM < spall.thickness) ? blk.thicknessM : spall.thickness;
                blk.thicknessM -= cut;
                if (blk.thicknessM <= 0.0) {
                    blk.thicknessM = 0.0;
                    blk.destroyed = true;
                }
            }
        }
        // 完整流程
        impactResult takeDamage(impactInput input) {
            // 保存切削前原始厚度，后续判断和计算都以此为基准
            double originalThickness = getBlockThickness(input.impactPosX);

            craterParameters crater = creater(input, mat);
            craterParameters craterFluid = fluid(input, mat);
            // 混合 crater
            double vRatio = input.impactVelocity / mat.soundSpeed;
            double t = min(max(0.0, (vRatio-0.45)), 1.0);
            crater.depth = craterFluid.depth * (1.0 - t) + crater.depth * t;
            crater.radius = craterFluid.radius * (1.0 - t) + crater.radius * t;

            // 穿透判断（用原始厚度）
            bool penetrated = (crater.depth > originalThickness);

            // 崩落：先 crater 再 spall（物理顺序：冲击波从坑底传到背板）
            spallParameters spall = {};
            if (!penetrated) {
                // 冲击波衰减距离 = 坑底到背板 = 原始厚度 - crater深度
                double effectiveThickness = max(0.0, originalThickness - crater.depth);
                spall = this->spall(input, mat, crater.radius, effectiveThickness);
                applyCrater(crater, input.impactPosX);   // 先切前表面
                applySpall(spall, input.impactPosX);      // 后切背板崩落
            } else {
                applyCrater(crater, input.impactPosX);    // 穿透：只切 crater
            }

            // 破片计算：用原始厚度计算 crater 体积（崩落切背面不影响前表面 crater 体积）
            expelParameters expel = this->expel(input, mat, crater, originalThickness);

            impactResult result;
            result.penetrated = penetrated;
            result.crater = crater;
            result.spall = spall;
            result.expel = expel;
            return result;
        }
    // 流体与爆炸侵彻
        // 纯爆炸侵彻 crater (Holsapple π-定理, 强度主导区)
        // 形状: 回转抛物体, depth/radius = SF
        craterParameters creater(impactInput input, material mat) {
            // 弹体质量: ρ_p × π × r² × L
            double projMass = input.projectileMaterial.density * PI
                            * input.projectileRadius * input.projectileRadius
                            * input.projectileLength;

            // π₃ = H_t / (ρ_t · v²)  —— 无量纲强度数
            double pi3 = mat.hardness/ (mat.density * input.impactVelocity * input.impactVelocity);

            // π_V = K · π₃^(−1.5μ)  —— 无量纲 crater 体积
            double piV = K * std::pow(pi3, -1.5 * MU);

            // V_crater = π_V · m / ρ_t  —— 物理 crater 体积
            double vCrater = piV * projMass / mat.density;

            // 回转抛物体: V = (π/2) · r² · d = (π/2) · sf · r³
            // → r = ∛(2V / (π · sf)),  d = sf · r
            double radius = std::cbrt(2.0 * vCrater / (PI * mat.SF));
            double depth  = mat.SF * radius;

            return {depth, radius};
        }
        //流体侵彻深度计算
        craterParameters fluid(impactInput input, material mat) {
            //直接面密度对消挖洞
            double depth = input.projectileLength * input.projectileMaterial.density / mat.density;
            // 斜撞击：法向深度 = 弹道深度 × cosθ
            double cosA = std::cos(input.angleOfImpact);
            depth *= cosA;
            // 表面 crater 沿撞击方向拉长：有效半径 × 1/cosθ，clamp 防掠射发散
            double radius = input.projectileRadius * min(1.5*min(input.impactVelocity, mat.soundSpeed)/ mat.soundSpeed, 3.0);
            if (cosA > 0.1) radius /= cosA;
            else           radius /= 0.1;  // >80° 掠射，半径饱和
            return craterParameters{depth, radius};
        }
    //破片与冲击波
        // 崩落计算 (简化版)，与破片互斥
        // - 只返回崩落物理量, 不修改甲块 (由 takeDamage 统一调度)
        // - 砍掉 2D 网格遍历, 用解析公式直接算质量/速度
  
        spallParameters spall(impactInput input, material mat, double craterRadius, double blockThickness) {
            spallParameters result{};

            if (blockThickness <= 0.0) return result;

            // 1. 背板质点速度: 冲击波指数衰减
            double decayLen = (input.projectileLength > 1e-6) ? input.projectileLength : 1e-6;
            double up = input.impactVelocity * std::cos(input.angleOfImpact)
                      * std::exp(-blockThickness / decayLen);

            // 2. 反射拉伸应力 vs 动态层裂强度
            double sigmaPull  = mat.density * mat.soundSpeed * up;
            double sigmaSpall = mat.hardness * 0.12;   // 动态层裂强度 ≈ 压缩强度 12%

            if (sigmaPull <= sigmaSpall) return result;

            // 3. 崩落厚度: 超应力比例 × 剩余厚度 × 最大崩落比
            double rOver  = std::clamp((sigmaPull - sigmaSpall) / sigmaSpall, 0.0, 1.0);
            double hSpall = rOver * blockThickness * mat.Rmax;

            // 4. 崩落半径: 受 crater 和冲击波扩散共同影响
            double rBack  = input.projectileRadius + blockThickness * 0.5;  // 冲击波扩散半角 tan(26.6°)≈0.5
            double rSpall = std::max(rBack, craterRadius);

            // 5. 质量: πr²h 圆柱近似 (实际浅碟形约 50~70%, 不再修正)
            double mSpall = mat.density * PI * rSpall * rSpall * hSpall;

            // 6. 速度: 能量法, 崩落动能 ≤ 撞击能 10%
            double eImpact = 0.5 * input.projectileMaterial.density * PI
                           * input.projectileRadius * input.projectileRadius
                           * input.projectileLength * input.impactVelocity * input.impactVelocity;
            double vMax = (mSpall > 0.0)
                ? std::sqrt(2.0 * eImpact * 0.10 / mSpall) : 0.0;
            double vSpall = (up < vMax) ? up : vMax;

            // 7. 碎片化: 脆度越高碎片越小
            //    lChar ∝ (1 − brittleness), 脆度1→粉尘, 脆度0→整块
            double lChar = rSpall * (1.0 - mat.brittleness);
            lChar = std::clamp(lChar, 0.001, rSpall);
            double mFrag = mat.density * lChar * lChar * lChar;
            int    nFrag = (mSpall > mFrag) ? static_cast<int>(std::round(mSpall / mFrag)) : 1;

            result.mass      = mSpall;
            result.velocity  = vSpall;
            result.count     = nFrag;
            result.angle     = std::atan2(rSpall, blockThickness);  // 喷射半角
            result.radius    = rSpall;
            result.thickness = hSpall;

            return result;
        }
        //  破片计算
        expelParameters expel(impactInput input, material mat, craterParameters crater, double blockThickness) {
            expelParameters result{};
            // 1.计算挖去抛物线状体积，注意超过甲片厚度的部分不计入
            //    回转抛物体 z(r)=D·(1−r²/R²), 截断于板厚 T
            //    V_full = (π/2)·R²·D,  V_cap = πR²·[D/2 − T + T²/(2D)]
            //    V = V_full − V_cap = πR²·(T − T²/(2D))
            double tEff = std::min(crater.depth, blockThickness);
            double vCrater = PI * crater.radius * crater.radius
                           * (tEff - tEff * tEff / (2.0 * crater.depth));
            // 2.计算挖去体积的质量
            double mCrater = vCrater * mat.density;
            // 3.计算撞击放能，扣除 crater 形成功（克服靶材强度挖坑的能耗）
            double eImpact = 0.5 * input.projectileMaterial.density * PI
                           * input.projectileRadius * input.projectileRadius
                           * input.projectileLength * input.impactVelocity * input.impactVelocity;
            double eCrater = mat.hardness * vCrater;           // crater 形成功 = 强度 × 体积
            double eAvail  = eImpact - eCrater;                // 可用于气化+碎片加速的剩余能量
            if (eAvail < 0.0) eAvail = 0.0;                    // 极端低速：全部动能耗在挖坑上
            // 4.计算蒸发量，最多50%可用能用于蒸发
            double eVaporRatio = std::min(0.5, max(0.0, input.impactVelocity / mat.soundSpeed - 0.5));
            double mVapor = (mat.eVapor > 0.0) ? eVaporRatio * eAvail / mat.eVapor : 0.0;
            // 5.计算剩余质量
            double mSolid = mCrater - mVapor;
            double mEff = (mCrater > 0.0) ? mCrater : 1.0;
            // 6.计算均速，假设蒸发物和固体碎片的平均速度相同
            double vAvg = sqrt(2.0 * eVaporRatio * eAvail / mEff);
            // 7. 破片中位质量 (Grady-Kipp)
            //    特征尺寸 ∝ (1 − brittleness), 和崩落保持一致
            double lChar = crater.radius * (1.0 - mat.brittleness);
            lChar = std::clamp(lChar, 0.001, crater.radius);
            double mMedian  = mat.density * lChar * lChar * lChar;
            int    nFrag    = (mSolid > mMedian)
                            ? static_cast<int>(std::round(mSolid / mMedian)) : 1;
            // 8. 计算出射长度
            double velCorr = max(1.0, 2.0*input.impactVelocity / mat.soundSpeed);
            //如果穿透才有杆，否则0
            double exitLength = 0;
            if(crater.depth >= blockThickness) 
            exitLength = max(0.0, (input.projectileLength*input.projectileMaterial.density - blockThickness*mat.density * velCorr)/mat.density);
            // 9. 填入结果
            result.fragments.mass     = mMedian;
            result.fragments.velocity = vAvg;
            //穿透才有后向喷射，否则全是前向喷射
            if(crater.depth > blockThickness) {
                result.fragments.count[0] = nFrag / 2;               // 前向
                result.fragments.count[1] = nFrag - nFrag / 2;       // 后向
            } else {
                result.fragments.count[0] = nFrag;                   // 全部前向
                result.fragments.count[1] = 0;                       // 无后向
            }
            result.fragments.angleF   = std::atan2(crater.radius, crater.depth);
            result.fragments.angleR   = min(PI/3, vAvg / mat.soundSpeed); // 后向喷射角度不超过 60°
            result.fragments.exitLength = exitLength;
            result.plasma.PlsmaEnergy  = mVapor * mat.eVapor;
            result.plasma.PlsmaImpulse = mVapor * vAvg;

            return result;

        }
};
