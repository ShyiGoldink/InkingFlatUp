#pragma once

#include <string>
#include <utility>

#include <scene/InkingSceneLibrary.h>

/*
 InkingScene 专用的 RAII 登记令牌。
 构造时把场景登记进 InkingSceneLibrary，析构时自动注销。
 把它放在场景类里当成员，在构造函数末尾 emplace，可移动、不可拷贝。
*/
class InkingRegisterToken {
public:
    //场景库的注册结果类型
    using Result = InkingSceneLibrary::RegisterResult;
    //构造即登记：传入登记用的场景名与被登记的场景指针
    InkingRegisterToken(std::string name, InkingScene* scene)
        : _name(std::move(name)), _scene(scene) {
        //场景为空或者名字为空不进行登记
        if (!_shouldRegister()) {
            _result = Result::Invalid;
            return;
        }
        _result = InkingSceneLibrary::RegisterScene(_name, _scene);
        //只有 Ok 才算真的登记上了
        _active = (_result == Result::Ok);
    }

    ~InkingRegisterToken() noexcept {
        if (_active) {
            //注销要能容忍库已经先退出，库内部用的是函数内静态量，谁先登记就把库先拉起来，所以正常路径下库一定还在。
            InkingSceneLibrary::UnregisterScene(_name, _scene);
        }
    }

    // 禁止拷贝
    InkingRegisterToken(const InkingRegisterToken&) = delete;
    InkingRegisterToken& operator=(const InkingRegisterToken&) = delete;
    //移动构造函数，只搬运状态，不改变在场景库中的登记
    InkingRegisterToken(InkingRegisterToken&& other) noexcept
        : _name(std::move(other._name)),
          _scene(other._scene),
          _result(other._result),
          _active(other._active) {
        other._scene = nullptr;
        other._active = false;
        other._result = Result::Invalid;
    }

    InkingRegisterToken& operator=(InkingRegisterToken&& other) noexcept {
        if (this != &other) {
            // 先把自己手上那份注销掉，再接别人的
            if (_active) {
                InkingSceneLibrary::UnregisterScene(_name, _scene);
            }
            _name = std::move(other._name);
            _scene = other._scene;
            _result = other._result;
            _active = other._active;

            other._scene = nullptr;
            other._active = false;
            other._result = Result::Invalid;
        }
        return *this;
    }

    //登记用的场景名
    const std::string& GetName() const noexcept { return _name; }
    //被登记的场景指针
    InkingScene* GetScene() const noexcept { return _scene; }
    //这条登记是否真的进了库
    bool IsRegistered() const noexcept { return _active; }
    //库给出的注册结果
    Result GetResult() const noexcept { return _result; }

private:
    //判断场景是否能被登记
    bool _shouldRegister() const noexcept {
        return _scene != nullptr && !_name.empty();
    }
    //登记用的场景名
    std::string _name;
    //非拥有关系，搬走之后为 nullptr
    InkingScene* _scene = nullptr;
    //库给出的注册结果
    Result _result = Result::Invalid;
    //是否真的登记进入了库
    bool _active = false;
};
