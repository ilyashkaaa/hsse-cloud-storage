package ru.hsse.cloudstorage.repository;

import ru.hsse.cloudstorage.model.User;

import java.util.List;
import java.util.Optional;
import java.util.UUID;

public interface UserRepository {

    /** Бросает EmailAlreadyExistsException, если email уже занят. */
    void save(User user);

    Optional<User> findById(UUID id);

    Optional<User> findByEmail(String email);

    List<User> findAll();

    /** @return false, если пользователя с таким id нет. */
    boolean update(User user);

    /** @return false, если пользователя с таким id нет. */
    boolean deleteById(UUID id);
}
